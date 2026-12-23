# Subckt graph match

Finds which HSPICE subckts in a group are the same circuit as your example subckts. It compares the wiring as
graphs. Subckt, net and device names are not compared, so renamed or restyled netlists still match. Names are only
used to recognise supplies (`vdd`, `vss` ...) and device types (`nch`, `pch_svt_mac` ...).

## Run the demo

    python3 subckt_match.py --examples demo/examples --candidates demo/candidates --lib demo/cells \
                            --truth demo/truth.csv --html report.html

19 examples, 88 candidates with meaningless names, about 15 seconds. Open `report.html` to see the result.
Python 3.6 or newer, nothing to install (tested on 3.11, 3.12 and 3.13). If numpy and scipy are present, large
blocks run faster.

## Run it on your netlists

1. Put the example netlists in one folder and the candidate netlists in another.
2. Check that a netlist is read correctly. Pick one subckt you know well:

       python3 subckt_match.py --examples ex --candidates cand --show my_sense_amp

   It lists the supplies, the device counts and every branch it sees.
3. Run the match:

       python3 subckt_match.py --examples ex --candidates cand --html report.html --csv matches.csv

If something is read wrongly:

| You see | Add |
|---|---|
| "called subckts have no definition" | `--lib folder_with_those_cells` |
| a transistor or resistor macro is not recognised | `--map my_macro=n` (kinds: n p r c l d npn pnp block) |
| a supply is not recognised | `--power "^vint"` or `--ground "^vneg"` |
| extracted netlist with parasitic R and C | `--ignore-rc` |

## Read the result

| Status | Meaning | What to do |
|---|---|---|
| SAME | proven to be the same circuit | accept |
| LIKELY | score 85 or more, and at least 5 ahead of the next example | accept, glance at the differences |
| REVIEW | score 65 to 85, a close race, a very small circuit, or an example inside a bigger block | look at the differences |
| NO MATCH | nothing is close | skip |

The verdict says how the match was found:

- **IDENTICAL**: same graph after merging fingers and dropping dummies.
- **EQUIVALENT**: the same circuit, but the order inside a series stack differs, or a supply was recognised on one
  side only (the note says which).
- **CONTAINS** / **PART OF**: one circuit sits completely inside the other.
- **SIMILAR**: not the same. The score is the average of two shares: how much of the example's wiring is found in
  the candidate, and how much of the candidate's wiring the example explains.
- **(N/P swapped)**: matches the example with NMOS and PMOS exchanged, such as a PMOS-input version of an amplifier.

The report also lists the net map (which candidate pin is `clk`), the device map, and what is extra, missing or
connected differently.

## Check the accuracy on your own blocks

Write the answers you are sure of in a CSV with two columns, `candidate,example`. Use `none` for a candidate that
should match nothing. Then add `--truth answers.csv`. The run prints the hit rate and lists every disagreement.
To compare with another method, such as LLM subagents, put its picks in that file.

## Use it with AI agents

`--json matches.json` writes the status, net map and differences for each candidate. Let the graph step settle SAME
and LIKELY, and send only the REVIEW rows to an agent, together with their listed differences.

## How it works

1. Read and flatten. Handles hierarchy, parameters, `.include`, `.global`, PDK macros called with X, CDL style.
2. Clean up. Merges fingers and unit R/C, ignores drain/source swaps, drops dummies, decaps and antenna diodes.
3. Exact tests. Graph isomorphism (same circuit) and subgraph isomorphism (one inside the other). Each positive
   answer is checked pin by pin before it is reported.
4. Alignment for the rest. Finds the net map and device map that keep the most connections. A pair is skipped only
   when an upper bound proves it cannot reach the minimum score.

A trained graph neural network was not used: it needs many labelled circuits and cannot prove a match.

## Measured accuracy

`python3 benchmark/benchmark.py` disguises circuits with known answers and asks for the right one of 27 examples.

| Candidate is | Cases | Right example first | Simple graph kernel | Device counts |
|---|---|---|---|---|
| an exact copy, disguised | 162 | 100% | 100% | 88.9% |
| a hand-made design variant | 192 | 96.9% | 93.8% | 28.9% |
| changed at random in 1 place | 81 | 97.5% | 97.5% | 58.0% |
| changed at random in 2 places | 81 | 100% | 91.4% | 40.5% |
| changed at random in 3 places | 81 | 98.8% | 88.9% | 32.9% |
| changed at random in 4 places | 81 | 93.8% | 71.6% | 23.5% |

None of the 777 candidates was wrongly marked SAME or LIKELY, including 90 unrelated circuits.

These are textbook circuits written for this test, not production netlists. 21 of them were written after the
ranking method was fixed; on those it was right in 181 of 183 cases. That run also showed one wrong LIKELY, an
inverter taken for a variant of a 3-transistor driver, which is why very small circuits now go to REVIEW.

The proofs and the search were also checked with other tools (those scripts are not in this repo):

- 5,520 disguised copies: 5,505 proven to be the same circuit. Of the other 15, 8 had supplies without telling
  names and 7 were a passive RC filter with a diode added (diodes are kept in cells that have no transistors).
- networkx as referee on 4,186 pairs of different circuits and 3,603 single design changes: no wrong proof. In 5
  cases an R or C had been added next to an existing one, and the tool merges those on purpose.
- An exact solver as referee for the alignment search: best possible alignment found in 385 of 389 related pairs.

## Limits

- It compares wiring, not function. A transmission-gate XOR does not match a static CMOS XOR. Add one example per
  topology you want to find.
- Examples with fewer than about 6 transistors resemble many things. Trust only SAME for them.
- W/L does not affect the score. It only orders candidates that score the same, and is shown in the report.
- If supplies have no telling name and are not tied to any well, dummies may stay in and lower the score.

## Files

| File | Purpose |
|---|---|
| `subckt_match.py` | the tool, one file |
| `demo/` | examples, candidates, cells they call, answer key, result report |
| `benchmark/benchmark.py` | the accuracy test above |
| `benchmark/disguise.py` | rewrites a netlist so it looks different, or changes the circuit |
| `benchmark/test_reader.py` | checks unusual HSPICE spellings |
| `benchmark/circuits_*.sp` | the clean circuits used by the tests |
