"""Run N rtos cluster nodes in QEMU and route the frames between them.

Each node's link (PL011, first -serial) is a TCP connection to this
process, which forwards frames by destination; its console (mini UART,
second -serial) goes to <log-dir>/node<i>.log. The
router also plays the physics: it gives every node a crystal error (ppm
and offset) and, knowing them, computes each node's true clock error.

stdout, one tab-separated record per line:
  round  <round> <brier> <accuracy> <nodes>
  node   <node> <second> <jobs> <misses> <max_jitter_us> <max_response_us>
         <accuracy> <train_us> <model_round> <exchanges> <max_error_us>
         <max_half_rtt_us> <true_error_us>
"""

import argparse
import selectors
import shlex
import socket
import struct
import subprocess
import sys
import time
from dataclasses import dataclass, field
from pathlib import Path

# Wire format, kept equal to app/cluster/proto.h
FRAME_SYNC = 0x7E
FRAME_MAX_PAYLOAD = 64
NODE_ROUTER = 0xFE
NODE_ALL = 0xFF
MSG_HELLO = ord("H")
MSG_ASSIGN = ord("A")
MSG_START = ord("B")
MSG_ROUND = ord("R")
MSG_STATS = ord("S")
STATS_FORMAT = "<11IQq"
ROUND_FORMAT = "<HffB"

# Simulated crystal errors, cycled over the nodes
CRYSTAL_PPM = (30, 80, -120, 200, -50)


@dataclass
class Frame:
    destination: int
    source: int
    kind: int
    payload: bytes


@dataclass
class Node:
    ident: int
    connection: socket.socket
    process: subprocess.Popen[bytes]
    ppm: int
    offset_us: int
    received: bytearray = field(default_factory=bytearray)
    host_minus_raw_us: float = float("inf")
    alive: bool = True


def encode(frame: Frame) -> bytes:
    header = bytes([frame.destination, frame.source, frame.kind, len(frame.payload)])
    body = header + frame.payload
    return bytes([FRAME_SYNC]) + body + bytes([sum(body) & 0xFF])


def decode(buffer: bytearray) -> list[Frame]:
    """Take every complete frame off the front of buffer, dropping garbage."""
    frames: list[Frame] = []
    while True:
        start = buffer.find(FRAME_SYNC)
        if start < 0:
            buffer.clear()
            return frames
        del buffer[:start]
        if len(buffer) < 6:
            return frames
        length = buffer[4]
        if length > FRAME_MAX_PAYLOAD:
            del buffer[:1]
            continue
        if len(buffer) < 6 + length:
            return frames
        body = bytes(buffer[1 : 5 + length])
        if sum(body) & 0xFF != buffer[5 + length]:
            del buffer[:1]
            continue
        del buffer[: 6 + length]
        frames.append(Frame(body[0], body[1], body[2], body[4:]))


def crystal(ident: int) -> tuple[int, int]:
    """ppm and start offset (within +/- 0.5 s) of node ident's crystal."""
    ppm = CRYSTAL_PPM[ident % len(CRYSTAL_PPM)]
    offset_us = (ident * 7919 % 1000 - 500) * 1000
    return ppm, offset_us


def local_time(node: Node, raw_us: float) -> float:
    return raw_us + raw_us * node.ppm / 1e6 + node.offset_us


def launch(ident: int, port: int, arguments: argparse.Namespace) -> subprocess.Popen[bytes]:
    command = [
        *shlex.split(arguments.qemu), "-M", "raspi2b", "-kernel", str(arguments.kernel),
        "-display", "none", "-no-reboot", "-monitor", "none",
        # nodelay: QEMU writes a byte at a time, and Nagle plus delayed ACKs
        # would hold them for 40 ms
        "-chardev", f"socket,id=link,host=127.0.0.1,port={port},nodelay=on",
        "-serial", "chardev:link",
        "-serial", f"file:{arguments.log_dir / f'node{ident}.log'}",
    ]
    return subprocess.Popen(command, stdin=subprocess.DEVNULL)


def wait_for_hello(node: Node) -> None:
    """Block until the node's kernel says its link is up."""
    while True:
        data = node.connection.recv(4096)
        assert data, f"node {node.ident} closed its link before HELLO"
        node.received += data
        if any(frame.kind == MSG_HELLO for frame in decode(node.received)):
            return


def start_nodes(listener: socket.socket, arguments: argparse.Namespace) -> list[Node]:
    """Start the nodes one by one, so connection order gives the ids."""
    nodes: list[Node] = []
    port = listener.getsockname()[1]
    for ident in range(arguments.nodes):
        process = launch(ident, port, arguments)
        connection, _ = listener.accept()
        connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        ppm, offset_us = crystal(ident)
        node = Node(ident, connection, process, ppm, offset_us)
        wait_for_hello(node)
        payload = struct.pack("<BBiq", ident, arguments.nodes, ppm, offset_us)
        connection.sendall(encode(Frame(ident, NODE_ROUTER, MSG_ASSIGN, payload)))
        nodes.append(node)
    return nodes


def true_error_us(nodes: list[Node], node: Node, raw_us: int, synced_us: int) -> float:
    """Node's synced time minus node 0's clock at the same host instant.

    host = raw + host_minus_raw for every node, where host_minus_raw is the
    smallest arrival delay seen; the residual is the difference between the
    nodes' smallest one-way delays."""
    reference = nodes[0]
    host_us = raw_us + node.host_minus_raw_us
    return synced_us - local_time(reference, host_us - reference.host_minus_raw_us)


def report_stats(nodes: list[Node], node: Node, frame: Frame, arrived_us: float, began_us: float) -> None:
    fields = struct.unpack(STATS_FORMAT, frame.payload[: struct.calcsize(STATS_FORMAT)])
    jobs, misses, jitter, response, correct, total, train_us, model_round = fields[:8]
    exchanges, max_error, max_half_rtt, raw_us, synced_us = fields[8:]
    node.host_minus_raw_us = min(node.host_minus_raw_us, arrived_us - raw_us)
    accuracy = correct / total if total else 0.0
    error = true_error_us(nodes, node, raw_us, synced_us) if node.ident else 0.0
    record = (
        "node", node.ident, round((arrived_us - began_us) / 1e6), jobs, misses, jitter,
        response, f"{accuracy:.3f}", train_us, model_round, exchanges, max_error,
        max_half_rtt, f"{error:.0f}",
    )
    print("\t".join(str(value) for value in record), flush=True)


def report_round(frame: Frame) -> None:
    number, brier, accuracy, count = struct.unpack(ROUND_FORMAT, frame.payload)
    print(f"round\t{number}\t{brier:.4f}\t{accuracy:.3f}\t{count}", flush=True)


def route(nodes: list[Node], sender: Node, frame: Frame, arrived_us: float, began_us: float) -> None:
    if frame.destination == NODE_ROUTER and frame.kind == MSG_STATS:
        report_stats(nodes, sender, frame, arrived_us, began_us)
    elif frame.destination == NODE_ROUTER and frame.kind == MSG_ROUND:
        report_round(frame)
    elif frame.destination == NODE_ALL:
        for node in nodes:
            if node.alive:
                node.connection.sendall(encode(frame))
    elif frame.destination < len(nodes) and nodes[frame.destination].alive:
        nodes[frame.destination].connection.sendall(encode(frame))
    else:
        print(f"dropped frame for {frame.destination} from {sender.ident}", file=sys.stderr)


def read_link(node: Node, selector: selectors.BaseSelector) -> bytes:
    """Bytes the node sent; b"" once its link has closed, and then the node
    is dropped from routing."""
    try:
        data = node.connection.recv(4096)
    except ConnectionResetError:
        data = b""
    if not data:
        print(f"node {node.ident} closed its link", file=sys.stderr)
        selector.unregister(node.connection)
        node.alive = False
    return data


def serve(nodes: list[Node], seconds: float) -> None:
    selector = selectors.DefaultSelector()
    for node in nodes:
        selector.register(node.connection, selectors.EVENT_READ, node)
    began_us = time.monotonic_ns() / 1000
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        for key, _ in selector.select(timeout=0.1):
            node: Node = key.data
            data = read_link(node, selector)
            arrived_us = time.monotonic_ns() / 1000
            if not data:
                continue
            node.received += data
            for frame in decode(node.received):
                route(nodes, node, frame, arrived_us, began_us)


def parse_arguments() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--kernel", type=Path, required=True, help="cluster kernel.elf")
    parser.add_argument("--nodes", type=int, default=5)
    parser.add_argument("--seconds", type=float, default=60)
    parser.add_argument("--log-dir", type=Path, required=True, help="node console logs")
    parser.add_argument("--qemu", default="qemu-system-arm",
                        help="command that runs QEMU, e.g. a docker run prefix")
    return parser.parse_args()


def main() -> None:
    arguments = parse_arguments()
    arguments.log_dir = arguments.log_dir.resolve()
    assert 1 <= arguments.nodes < NODE_ROUTER, f"--nodes must be 1..{NODE_ROUTER - 1}"
    listener = socket.create_server(("127.0.0.1", 0))
    nodes = start_nodes(listener, arguments)
    for node in nodes:
        node.connection.sendall(encode(Frame(node.ident, NODE_ROUTER, MSG_START, b"")))
    print(f"started {len(nodes)} nodes", file=sys.stderr)
    try:
        serve(nodes, arguments.seconds)
    finally:
        for node in nodes:
            node.process.terminate()
            node.process.wait()


if __name__ == "__main__":
    main()
