# ADR 0009 — Random streams and numeric profile
Status: accepted-for-prototype
Date: 2026-12-21

## Context and evidence
TIME_AND_DETERMINISM requires explicit seed and algorithm, keyed streams and no RNG use by debug. Owner decision 2026-12-20: randomness in NPC choice, horse refusal, lane change and contact outcome, injury; movement itself has none; double precision; identical replay within one build and platform; bitwise identity across OS not needed for now.

## Decision
- Generator: PCG32 (XSH-RR) with stream keys derived by SplitMix64 from (seed, domain, FNV-1a 64 of the subject ID, counter). `rng_algorithm_version = 1`; pinned output in tests.
- One stream per key: e.g. (seed, laneChange, crewId, attempt number). An extra draw in one place cannot shift another; draws never depend on container order.
- Numbers are `double`. Replay identity is promised for the same build, platform and inputs. The outcome digest (FNV-1a over canonical state and events, crews by ID) is compared only within that profile.
- Movement, geometry and blocking are deterministic functions of state; diagnostics and presentation never draw.

## Alternatives
`std::mt19937` and standard distributions (distribution output differs across standard libraries); fixed point (not needed until cross-platform identity is asked for).

## Consequences and ownership
RNG state is derived, so a checkpoint needs only seed and counters (P6). Changing the algorithm or key derivation bumps `rng_algorithm_version`.

## Contract/version impact
None to input schema; seed is already in RaceInput.

## Verification and open questions
Tests: same key same stream, distinct keys distinct streams, unit draws in [0, 1), pinned output; replay digest equal; advance chunking and entry order do not change the digest. Open: cross-compiler identity (deferred by owner).
