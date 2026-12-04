#!/usr/bin/env python3
"""Plan diagnostic ordinary-input waypoints over an exported original floor mesh."""

from __future__ import annotations

import argparse
import heapq
import json
import math
import struct
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
from typing import Sequence

Point3 = tuple[float, float, float]
Triangle = tuple[Point3, Point3, Point3]


def _float_word(word: int) -> float:
    return struct.unpack("<f", struct.pack("<I", word))[0]


def load_floor(path: Path) -> list[Triangle]:
    document = json.loads(path.read_text(encoding="utf-8"))
    return [
        tuple(tuple(_float_word(word) for word in point) for point in row["point_words"])
        for row in document["floor"]
    ]


def build_graph(triangles: Sequence[Triangle]) -> list[tuple[int, ...]]:
    edge_owners: dict[tuple[Point3, Point3], list[int]] = defaultdict(list)
    for index, triangle in enumerate(triangles):
        for side in range(3):
            edge = tuple(sorted((triangle[side], triangle[(side + 1) % 3])))
            edge_owners[edge].append(index)

    neighbors = [set() for _ in triangles]
    for owners in edge_owners.values():
        for first in owners:
            neighbors[first].update(second for second in owners if second != first)
    return [tuple(sorted(row)) for row in neighbors]


def _height_at(x: float, z: float, triangle: Triangle) -> float | None:
    (x1, y1, z1), (x2, y2, z2), (x3, y3, z3) = triangle
    denominator = (z2 - z3) * (x1 - x3) + (x3 - x2) * (z1 - z3)
    if abs(denominator) < 1e-8:
        return None
    a = ((z2 - z3) * (x - x3) + (x3 - x2) * (z - z3)) / denominator
    b = ((z3 - z1) * (x - x3) + (x1 - x3) * (z - z3)) / denominator
    c = 1.0 - a - b
    if min(a, b, c) < -1e-5:
        return None
    return a * y1 + b * y2 + c * y3


def locate(triangles: Sequence[Triangle], point: Point3) -> tuple[int, float]:
    matches = [
        (abs(height - point[1]), index, height)
        for index, triangle in enumerate(triangles)
        if (height := _height_at(point[0], point[2], triangle)) is not None
    ]
    if not matches:
        raise ValueError(f"point X/Z is outside the original floor mesh: {point[0]}, {point[2]}")
    _, index, height = min(matches)
    return index, height


@dataclass(frozen=True)
class Route:
    triangle_indices: tuple[int, ...]
    waypoints: tuple[tuple[float, float], ...]
    length: float
    start_floor_y: float
    target_floor_y: float


def plan(triangles: Sequence[Triangle], start: Point3, target: Point3) -> Route:
    if not triangles:
        raise ValueError("original floor mesh is empty")
    neighbors = build_graph(triangles)
    start_triangle, start_y = locate(triangles, start)
    target_triangle, target_y = locate(triangles, target)
    centers = [
        tuple(sum(vertex[axis] for vertex in triangle) / 3.0 for axis in range(3))
        for triangle in triangles
    ]

    def distance(first: Point3, second: Point3) -> float:
        return math.hypot(first[0] - second[0], first[2] - second[2])

    frontier = [(distance(centers[start_triangle], centers[target_triangle]), 0.0, start_triangle)]
    costs = {start_triangle: 0.0}
    parents: dict[int, int] = {}
    while frontier:
        _, cost, current = heapq.heappop(frontier)
        if cost != costs.get(current):
            continue
        if current == target_triangle:
            break
        for neighbor in neighbors[current]:
            candidate = cost + distance(centers[current], centers[neighbor])
            if candidate >= costs.get(neighbor, math.inf):
                continue
            costs[neighbor] = candidate
            parents[neighbor] = current
            estimate = candidate + distance(centers[neighbor], centers[target_triangle])
            heapq.heappush(frontier, (estimate, candidate, neighbor))

    if target_triangle not in costs:
        raise ValueError("start and target floor triangles are disconnected")
    chain = [target_triangle]
    while chain[-1] != start_triangle:
        chain.append(parents[chain[-1]])
    chain.reverse()
    points = [(centers[index][0], centers[index][2]) for index in chain[1:]]
    if not points or math.hypot(points[-1][0] - target[0], points[-1][1] - target[2]) > 1e-3:
        points.append((target[0], target[2]))
    return Route(tuple(chain), tuple(points), costs[target_triangle], start_y, target_y)


def write_route(route: Route, output: Path, report: Path | None, annotation: str) -> None:
    output.write_text(
        "# Diagnostic direction-input waypoints from the original M01 floor triangle graph.\n"
        "# Not a runtime pathfinding asset.\n"
        + (f"# {annotation}\n" if annotation else "")
        + "".join(f"{x:.3f} {z:.3f}\n" for x, z in route.waypoints),
        encoding="ascii",
    )
    if report is not None:
        report.write_text(
            json.dumps(
                {
                    "scope": "offline diagnostic A* over original floor triangle adjacency only",
                    "annotation": annotation,
                    "runtime_assets_changed": False,
                    "start_triangle": route.triangle_indices[0],
                    "target_triangle": route.triangle_indices[-1],
                    "triangle_path": route.triangle_indices,
                    "floor_path_length_xz": route.length,
                    "start_floor_y": route.start_floor_y,
                    "target_floor_y": route.target_floor_y,
                    "waypoint_count": len(route.waypoints),
                    "waypoints_xz": route.waypoints,
                },
                indent=2,
            )
            + "\n",
            encoding="utf-8",
        )


def _point(values: Sequence[float]) -> Point3:
    if len(values) != 3 or any(not math.isfinite(value) for value in values):
        raise argparse.ArgumentTypeError("expected three finite coordinates")
    return values[0], values[1], values[2]


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("geometry", type=Path, help="geometry.json from navigation_geometry_probe")
    parser.add_argument("output", type=Path, help="new waypoint file for MainlineWaypointInput")
    parser.add_argument("--start", nargs=3, type=float, required=True, metavar=("X", "Y", "Z"))
    parser.add_argument("--target", nargs=3, type=float, required=True, metavar=("X", "Y", "Z"))
    parser.add_argument("--report", type=Path, help="optional route evidence JSON")
    parser.add_argument("--annotation", default="", help="scope note copied to route and evidence")
    args = parser.parse_args()
    route = plan(load_floor(args.geometry), _point(args.start), _point(args.target))
    if len(route.waypoints) > 64:
        raise ValueError(f"planned route exceeds the 64 waypoint input contract: {len(route.waypoints)}")
    write_route(route, args.output, args.report, args.annotation)
    print(f"triangles={len(route.triangle_indices)} waypoints={len(route.waypoints)} length_xz={route.length:.1f}")


if __name__ == "__main__":
    main()
