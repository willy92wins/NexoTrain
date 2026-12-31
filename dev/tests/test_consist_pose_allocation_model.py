"""Synthetic allocation/assignment model for ComputePoses, not an Enforce or motion benchmark."""
import json
import random
import unittest
from dataclasses import dataclass
from pathlib import Path


@dataclass
class Pose:
    piece_index: int = -1
    order_index: int = -1
    pos: tuple = (0, 0, 0)
    direction: tuple = (0, 0, 1)
    yaw_deg: float = 0.0
    pitch_deg: float = 0.0
    bogie_front: tuple = (0, 0, 0)
    bogie_rear: tuple = (0, 0, 0)
    clamped: bool = False


def compute_model(pieces, reverse, reuse, route=True):
    """Treat pose mathematics as controlled outputs; test storage and assignment only."""
    allocations = 0

    def allocate():
        nonlocal allocations
        allocations += 1
        return Pose()

    if not route or pieces is None:
        return [], False, allocations
    results = [allocate() for _ in pieces]
    last_clamped = False
    front_dist = 0.0
    for order_index in range(len(pieces)):
        piece_index = len(pieces) - 1 - order_index if reverse else order_index
        piece = pieces[piece_index]
        if piece is None:
            continue
        length, reversed_piece, front, rear, clamped = piece
        pose = results[piece_index] if reuse else allocate()
        pose.piece_index = piece_index
        pose.order_index = order_index
        pose.pos = (front_dist, length, order_index)
        pose.direction = (-1, 0, 0) if reversed_piece != reverse else (1, 0, 0)
        pose.yaw_deg = 180.0 if pose.direction[0] < 0 else 0.0
        pose.pitch_deg = 15.0 + order_index
        pose.bogie_front = front
        pose.bogie_rear = rear
        pose.clamped = clamped
        last_clamped |= clamped
        results[piece_index] = pose
        front_dist += length + 0.25
    return results, last_clamped, allocations


def piece_record(length, reversed_piece=False, i=0, clamped=False):
    return length, reversed_piece, (i, i + 1, i + 2), (-i, -i - 1, -i - 2), clamped


class ConsistPoseAllocationModel(unittest.TestCase):
    def compare(self, pieces, reverse=False, route=True):
        base, base_clamped, base_count = compute_model(pieces, reverse, False, route)
        candidate, candidate_clamped, candidate_count = compute_model(pieces, reverse, True, route)
        self.assertEqual(candidate, base)
        self.assertEqual(candidate_clamped, base_clamped)
        self.assertEqual(len({id(pose) for pose in candidate}), len(candidate))
        again, _, _ = compute_model(pieces, reverse, True, route)
        self.assertFalse({id(pose) for pose in candidate} & {id(pose) for pose in again})
        if pieces is None or not route:
            self.assertEqual((base_count, candidate_count), (0, 0))
        else:
            self.assertEqual((base_count, candidate_count),
                             (len(pieces) + sum(p is not None for p in pieces), len(pieces)))
            for index, value in enumerate(pieces):
                if value is None:
                    self.assertEqual(candidate[index], Pose())
        return base_count, candidate_count

    def test_shipped_seven_piece_consist(self):
        file = Path(__file__).resolve().parents[2] / "NexoTrain" / "data" / "consist.json"
        entries = json.loads(file.read_text(encoding="utf-8-sig"))["pieces"]
        pieces = [piece_record(p["length_m"], p.get("reversed", False), i, i == 2)
                  for i, p in enumerate(entries)]
        self.assertEqual(len(pieces), 7)
        for reverse in (False, True):
            self.assertEqual(self.compare(pieces, reverse), (14, 7))

    def test_partial_and_empty(self):
        pieces = [None, piece_record(6.0), None, piece_record(4.0, True, 2, True)]
        for reverse in (False, True):
            self.assertEqual(self.compare(pieces, reverse), (6, 4))
            self.compare([], reverse)
            self.compare(None, reverse)
            self.compare(pieces, reverse, route=False)

    def test_deterministic_cases_and_reference_independence(self):
        rng = random.Random(12761)
        for _ in range(600):
            pieces = [None if rng.randrange(5) == 0 else
                      piece_record(rng.randrange(1, 70) / 4, bool(rng.randrange(2)), i,
                                   rng.randrange(10) == 0)
                      for i in range(rng.randrange(18))]
            self.compare(pieces, bool(rng.randrange(2)))

    def test_actual_source_retains_one_allocation_site_and_all_fields(self):
        source = (Path(__file__).resolve().parents[2] / "NexoTrain" / "scripts" /
                  "3_Game" / "NexoTrain" / "NT_ConsistPose.c").read_text(encoding="utf-8")
        method = source.split("array<ref NT_PiecePose> ComputePoses(", 1)[1].split(
            "//! Allocation-free single-piece pose", 1)[0]
        self.assertEqual(method.count("new NT_PiecePose"), 1)
        self.assertIn("poses.Insert(new NT_PiecePose)", method)
        self.assertIn("NT_PiecePose pose = poses.Get(pieceIdx);", method)
        self.assertNotIn("poses.Set(", method)
        for field in ("pieceIndex", "orderIndex", "bogieFront", "bogieRear", "clamped",
                      "pos", "dir", "yawDeg", "pitchDeg"):
            self.assertIn("pose." + field + " =", method)


if __name__ == "__main__":
    unittest.main()