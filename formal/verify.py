#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-MITNC-1.1
# Copyright (c) 2026 Mewfeuille
"""Machine-checked bit-vector and integer lemmas for static_map.

Run with:  python formal/verify.py
Requires:  z3-solver (Python module ``z3``).

Each check proves the negation of the target property unsatisfiable.  The
lemmas mirror the exact unsigned arithmetic used by include/static_map.hpp:
32-bit XOR/mask operations, 32-bit unsigned remainder, power-of-two bucket
indexing, adaptive bucket-count branches, and the used-slot bitmap bound.
"""

import sys

import z3


def bv32(name):
    return z3.BitVec(name, 32)


def prove(name, assumptions, goal):
    solver = z3.Solver()
    solver.set("timeout", 60000)
    for assumption in assumptions:
        solver.add(assumption)
    solver.add(z3.Not(goal))
    result = solver.check()
    if result != z3.unsat:
        model = solver.model() if result == z3.sat else ""
        raise SystemExit(f"FAILED: {name} ({result})\n{model}")
    print(f"[proved] {name}")


def is_power_of_two_bv(value):
    return z3.And(z3.UGT(value, z3.BitVecVal(0, value.size())),
                  (value & (value - z3.BitVecVal(1, value.size()))) ==
                  z3.BitVecVal(0, value.size()))


def lemma_slot_bounds():
    n = bv32("n")
    high = bv32("high")
    mask = bv32("mask")
    prove("slot_of result is in [0, N) for N > 0",
          [z3.UGT(n, 0)],
          z3.ULT(z3.URem(high ^ mask, n), n))


def lemma_single_key_direct_mask():
    n = bv32("n")
    high = bv32("high")
    slot = bv32("slot")
    mask = high ^ slot
    prove("single-key mask = h1 XOR slot places exactly at slot",
          [z3.UGT(n, 0), z3.ULT(slot, n)],
          z3.URem(high ^ mask, n) == slot)


def lemma_bucket_index_bounds():
    mixed = z3.BitVec("mixed", 64)
    buckets = bv32("buckets")
    low = z3.Extract(31, 0, mixed)
    bucket = low & (buckets - z3.BitVecVal(1, 32))
    prove("bucket index is in [0, B) for power-of-two B > 0",
          [is_power_of_two_bv(buckets)],
          z3.ULT(bucket, buckets))


def lemma_power_of_two_reduction():
    x = bv32("x")
    for bit in range(32):
        n = z3.BitVecVal(1 << bit, 32)
        prove(f"URem(x, 2^{bit}) == x & (2^{bit} - 1)",
              [],
              z3.URem(x, n) == (x & (n - z3.BitVecVal(1, 32))))


def lemma_power_of_two_invariant():
    a = bv32("a")
    b = bv32("b")
    mask = bv32("mask")
    for bit in range(32):
        n = z3.BitVecVal(1 << bit, 32)
        low_bits = n - z3.BitVecVal(1, 32)
        colliding = ((a ^ b) & low_bits) == z3.BitVecVal(0, 32)
        slots_equal = z3.URem(a ^ mask, n) == z3.URem(b ^ mask, n)
        prove(f"N=2^{bit}: equal low bits => equal slot for every mask",
              [colliding], slots_equal)
        prove(f"N=2^{bit}: different low bits => distinct slot for every mask",
              [z3.Not(colliding)], z3.Not(slots_equal))


def lemma_adaptive_bucket_count_is_power_of_two():
    n = bv32("n")
    base = bv32("base")
    half = z3.LShR(base, z3.BitVecVal(1, 32))
    condition = z3.And(z3.UGT(base, 1), z3.ULT(n, half * z3.BitVecVal(3, 32)))
    chosen = z3.If(condition, half, base)
    prove("adaptive bucket_count remains a positive power of two",
          [z3.UGT(n, 0), is_power_of_two_bv(base), z3.ULE(base, n)],
          is_power_of_two_bv(chosen))


def lemma_adaptive_load_bounds():
    n = z3.Int("n")
    base = z3.Int("base")
    selected = z3.Int("selected")
    condition = z3.And(base > 1, base % 2 == 0, n < (base / 2) * 3)
    chosen = z3.If(condition, base / 2, base)
    prove("for base > 1, adaptive load N/B lies in [1.5, 3)",
          [n >= 1, base > 1, base % 2 == 0, base <= n, n <= 2 * base,
           selected == chosen],
          z3.And(2 * n >= 3 * selected, n < 3 * selected))
    prove("base == 1 handles N in {1, 2} without halving",
          [n >= 1, n <= 2, base == 1],
          z3.If(condition, base / 2, base) == 1)


def lemma_used_words_bound():
    n = z3.Int("n")
    slot = z3.Int("slot")
    used_words = n / 64 + z3.If(n % 64 != 0, 1, 0)
    prove("used bitmap has a word for every slot in [0, N)",
          [n >= 1, slot >= 0, slot < n],
          slot / 64 < used_words)


def main():
    print(f"Z3 {z3.get_version_string()}")
    lemma_slot_bounds()
    lemma_single_key_direct_mask()
    lemma_bucket_index_bounds()
    lemma_power_of_two_reduction()
    lemma_power_of_two_invariant()
    lemma_adaptive_bucket_count_is_power_of_two()
    lemma_adaptive_load_bounds()
    lemma_used_words_bound()
    print("All Z3 lemmas proved (unsat of every negation).")


if __name__ == "__main__":
    main()
