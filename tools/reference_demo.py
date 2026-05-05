from __future__ import annotations

import hashlib
from dataclasses import dataclass


BASE = 4
BLOCKS = 96
POW_BITS = 10
TARGET_HEIGHT = 10
SUFFIX_M = 20


def sha256(data: bytes) -> bytes:
    return hashlib.sha256(data).digest()


def u32le(value: int) -> bytes:
    return value.to_bytes(4, "little")


def has_leading_zero_bits(digest: bytes, bits: int) -> bool:
    remaining = bits
    for byte in digest:
        if remaining >= 8:
            if byte != 0:
                return False
            remaining -= 8
        elif remaining == 0:
            return True
        else:
            return byte >> (8 - remaining) == 0
    return True


@dataclass
class BlockHeader:
    height: int
    prev_hash: bytes
    leap_hash: bytes
    data_hash: bytes
    nonce: int = 0

    def hash(self) -> bytes:
        return sha256(
            u32le(self.height)
            + self.prev_hash
            + self.leap_hash
            + self.data_hash
            + u32le(self.nonce)
        )


def leap_width(height: int, base: int) -> int:
    if height == 0:
        return 1
    exp = base if height % base == 0 else height % base
    return base**exp


def leap_target(height: int, base: int) -> int:
    width = leap_width(height, base)
    return 0 if width >= height else height - width


def make_chain(count: int, base: int, pow_bits: int) -> list[BlockHeader]:
    zero = bytes(32)
    chain = [BlockHeader(0, zero, zero, sha256(b"leapchain-genesis"))]
    for height in range(1, count):
        block = BlockHeader(
            height=height,
            prev_hash=chain[-1].hash(),
            leap_hash=chain[leap_target(height, base)].hash(),
            data_hash=sha256(f"firmware-hash-{height}".encode()),
        )
        while not has_leading_zero_bits(block.hash(), pow_bits):
            block.nonce += 1
        chain.append(block)
    return chain


def path_with_endpoints(head: int, target: int, base: int, min_pow_blocks: int = 0) -> list[int]:
    path = [head]
    while path[-1] > target:
        last = path[-1]
        dist = last - target
        e = 0
        width = 1
        while width <= dist // base:
            width *= base
            e += 1

        if e > 0:
            steps = (last + base - (e % base)) % base
            for _ in range(steps):
                if path[-1] <= target:
                    break
                path.append(path[-1] - 1)

        available = path[-1] - target
        width = base**e
        if e == 0:
            leaps = available
        elif min_pow_blocks == 0:
            leaps = available // width
        else:
            numerator = available - min_pow_blocks + len(path) - 1
            leaps = max(0, numerator // (width - 1))
            leaps = min(leaps, available // width)

        if leaps == 0 and path[-1] > target:
            path.append(path[-1] - 1)
            continue

        for _ in range(leaps):
            if path[-1] <= target:
                break
            path.append(path[-1] - width)
    return path


def proof_indices(head: int, target: int, base: int, min_pow_blocks: int = 0) -> list[int]:
    path = path_with_endpoints(head, target, base, min_pow_blocks)
    return path[1:-1]


def header_links_to(current: BlockHeader, previous: BlockHeader, base: int) -> bool:
    if current.height == previous.height + 1 and current.prev_hash == previous.hash():
        return True
    return leap_target(current.height, base) == previous.height and current.leap_hash == previous.hash()


def verify_path(
    target: BlockHeader,
    head: BlockHeader,
    proof: list[BlockHeader],
    base: int,
    pow_bits: int | None = None,
) -> int:
    path = [head, *proof, target]
    pow_count = 0
    for current, previous in zip(path, path[1:]):
        assert current.height > previous.height
        assert header_links_to(current, previous, base)
        if pow_bits is not None:
            assert has_leading_zero_bits(current.hash(), pow_bits)
            pow_count += 1
    return pow_count


def main() -> None:
    chain = make_chain(BLOCKS, BASE, POW_BITS)
    target = chain[TARGET_HEIGHT]
    head = chain[-1]
    target_data = f"firmware-hash-{TARGET_HEIGHT}".encode()

    infix = proof_indices(head.height, target.height, BASE)
    suffix = proof_indices(head.height, target.height, BASE, SUFFIX_M)
    assert target.data_hash == sha256(target_data)
    verify_path(target, head, [chain[i] for i in infix], BASE)
    pow_count = verify_path(target, head, [chain[i] for i in suffix], BASE, POW_BITS)
    assert pow_count >= SUFFIX_M

    print("LeapChain reference demo")
    print(f"base={BASE} blocks={BLOCKS} pow_bits={POW_BITS}")
    print(f"target={target.height} head={head.height} distance={head.height - target.height}")
    print(f"infix proof ({len(infix)} blocks): {infix}")
    print(f"suffix proof ({len(suffix)} blocks, m={SUFFIX_M}, counted={pow_count}): {suffix}")
    print(f"target hash={target.data_hash.hex()[:16]}... head hash={head.hash().hex()[:16]}...")
    print("verification=OK")


if __name__ == "__main__":
    main()
