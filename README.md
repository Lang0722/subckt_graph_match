# Subckt graph match

Takes a list of example circuits and any number of candidate circuits. For each candidate it finds the examples with a
similar **topology** or the same **function**, and shows the evidence: which net is which, which device is which, and
what is different.

Circuits are compared as graphs. Names do not matter, so renamed or restyled netlists still match. They are only used to
recognise supplies (`vdd`, `vss` ...).

This is a C++17 library without dependencies. The matcher knows nothing about netlist formats: it takes nets and devices
from whatever tool you have. It works directly with [netlist-db](https://github.com/Lang0722/netlist-db), a complete
front end for HSPICE netlists. A small SPICE reader and a command-line tool come along, so that you can use it right
away.

## Build

```bash
cmake -S . -B build
```

```bash
cmake --build build -j4
```

You need CMake 3.15 and a C++17 compiler. It was tested with GCC 9 and 13 and with Clang 18, on Linux. To run the tests:
`cd build && ctest -j4`.

To read netlists with netlist-db, add `-DSGM_NETLIST_DB=path/to/netlist-db` to the first command. See
[below](#read-netlists-with-netlist-db).

## Try it

```bash
build/subckt_match --examples demo/examples --candidates demo/candidates --lib demo/cells \
                   --truth demo/truth.csv --html report.html
```

This compares 88 candidates with meaningless names with 19 examples, in less than a second. Open `report.html` to see
the result. `subckt_match --help` lists all options.

## Match a top netlist against your examples

```bash
build/subckt_match --examples my_blocks.sp --candidates top.sp --csv result.csv
```

Every `.subckt` in the top netlist is a candidate, with all that it calls. Every `.subckt` in the other file is an
example, unless another example calls it. The result shows the best candidates for each example and the best example for
each candidate. For more than 200 candidates, the second list is only in the file.

An example is found

- as a cell of its own, whatever its names, pins, hierarchy and fingers are,
- as a part of a larger cell. There, its pins can be tied to a supply or to each other, left open, or shared with other
  devices,
- and if it was changed, as long as 85% of it are there.

If a cell contains an example, so do all cells that call it. The smallest one is listed first, because the score also
says how much of the cell the example explains.

Cells with more than 1,000,000 devices are left out, and a note says so. What they call is compared nevertheless.

## Use it from Claude Code

This repository has a skill for Claude Code, `topology-extraction`. Open Claude Code here and ask, for example: *find the
cells of top.sp that look like the circuits in my_blocks.sp*. It extracts the cells with netlist-db, compares them as
above, and sums up the result in one list. As a backup, a subagent looks at the few suspects: cells in REVIEW whose best
example the matcher can neither accept nor rule out. It cannot change anything else, and the result is complete without it.
The steps are in [SKILL.md](.claude/skills/topology-extraction/SKILL.md);
[postprocess.py](.claude/skills/topology-extraction/scripts/postprocess.py) is the place for steps of your own after that.

## Read the result

| Status | Meaning | What to do |
|---|---|---|
| SAME | Proven to be the same circuit, once fingers are merged and dummies are dropped | accept |
| SAME FUNCTION | Wired differently, but it does the same. For logic circuits | accept, if the function is what you look for |
| LIKELY | A variant: score 85 or more, and at least 5 ahead of the next example | accept, glance at the differences |
| REVIEW | Related: score 65 to 85, a close race, little in common that is special, or a bigger block with an example in it, unchanged or changed | look at the differences |
| NO MATCH | Nothing is close | skip |

Each match also says how the two are related:

- **IDENTICAL**: the same graph.
- **EQUIVALENT**: the same circuit, but a series stack has another order or is split in another way, or a supply was
  recognised on one side only. A note says which.
- **CONTAINS** / **PART OF**: one circuit sits completely inside the other. If pins are tied together there, or other
  devices are connected to inner nets, a note says which.
- **CONTAINS VARIANT**: 85% or more of the example is found somewhere in a bigger candidate.
- **SIMILAR**: not the same. The score is the average of two shares: how much of the example's wiring is found in the
  candidate, and how much of the candidate's wiring the example explains. Connections to a supply and inside an ordinary
  gate count one half.
- **(N/P swapped)**: matches with NMOS and PMOS exchanged, such as a PMOS-input version of an amplifier.

The first three are proofs. A block lists all examples that it contains, not only the best ones. The others are the best
pin-by-pin alignment that was found, with a list of what is extra, missing or connected differently. If an example is
proven to be there, no likeness of it is listed.

A circuit that is the same as one example can also do the same as another one, or contain it. That is listed as well.

All logic circuits consist of the same gates, and small things resemble each other. So a likeness is only listed if both
circuits share enough connections outside of ordinary gates, and closed loops among them. Examples that are inside a
candidate, but as common as an inverter, are only named in a note. So are those of which little is left there because
their pins are tied.

## Ask for some types of matches only

```bash
build/subckt_match --examples my_blocks.sp --candidates top.sp --only same same-function contains --csv result.csv
```

lists the cells that are the same as an example, do the same, or contain it, and nothing else. All other candidates are
left out, on the screen and in all files. Only those that could not be decided are kept, as REVIEW with a note.

| Type | What it stands for | In a complete CSV or JSON file |
|---|---|---|
| `same` | the same circuit | `verdict` is IDENTICAL or EQUIVALENT |
| `same-function` | wired differently, but it does the same | `same_function` is yes, or true |
| `contains` | the example is inside a larger cell | `verdict` is CONTAINS |
| `part-of` | the cell is a part of the example | `verdict` is PART OF |
| `contains-variant` | a changed example is inside a larger cell | `verdict` is CONTAINS VARIANT |
| `similar` | a likeness | `verdict` is SIMILAR |
| `swapped` | any of these ways to be wired, but with NMOS and PMOS exchanged. It counts as none of the others | `np_swapped` is yes, or true |

`--except` takes all types but the ones that follow. The matches are always the same as in a complete run. Only `status`
and `rank` can differ, because they tell about the matches that are listed. An example that is a mere gate, such as an
inverter, is not listed for the cells that contain it, because nearly all of them do. If you leave out the last three
types, it takes less time, because then no likenesses are searched for.

In C++, set `options.only`, or tell the matches of a complete result apart with `is()`:

```cpp
sgm::Options options;
options.only = {sgm::MatchType::same, sgm::MatchType::same_function, sgm::MatchType::contains};
sgm::Matcher matcher(options);
matcher.add_example(example);

const sgm::Result result = matcher.match(candidate);
for (const sgm::Match& m : result.matches) {
  if (m.is(sgm::MatchType::contains)) std::cout << result.candidate << " contains " << m.name << "\n";
}
```

## Feed it from your own tools

**In C++.** Fill in nets and devices, and hand them over. [demo/own_input.cpp](demo/own_input.cpp) is a complete program.

```cpp
#include "sgm/matcher.h"

sgm::Circuit inverter = sgm::CircuitBuilder("inv")
    .port("a").port("z").port("vdd", sgm::Role::power).port("vss", sgm::Role::ground)
    .device("nmos", "mn", {"z", "a", "vss", "vss"}, 10)   // drain, gate, source, bulk; W/L
    .device("pmos", "mp", {"z", "a", "vdd", "vdd"}, 20)
    .build();

sgm::Matcher matcher;                      // options, such as the minimum score, go in here
matcher.add_example(inverter);             // as many as you like
sgm::Result r = matcher.match(candidate);  // can be called from many threads at once
```

`r.status` is the answer, and `r.matches` holds the best examples with their score, net map, device map and differences.
For large numbers of candidates, `match_stream()` loads and compares them on all cores without keeping them in memory.

In your `CMakeLists.txt`, use `add_subdirectory(subckt_graph_match)` or, after `cmake --install build`,
`find_package(sgm)`. Then link `sgm::sgm`. With `-DSGM_SPICE=OFF` only the matcher is built.

**In any other language.** Write one JSON object per circuit and line, and pass the `.jsonl` file to `subckt_match` like
a netlist. `--json FILE` writes the results in the same way. `--export FILE` turns SPICE files into this format.

```json
{"name": "inv", "ports": ["a", "z", "vdd", "vss"], "power": ["vdd"], "ground": ["vss"], "devices": [{"name": "mn", "type": "nmos", "pins": ["z", "a", "vss", "vss"], "size": 10}, {"name": "mp", "type": "pmos", "pins": ["z", "a", "vdd", "vdd"], "size": 20}]}
```

Only `devices` with `type` and `pins` are needed. Without `power` and `ground`, supplies are recognised by their names;
without `ports`, nets with a loose end are taken for ports. The details are in [json.h](include/sgm/json.h).

## Read netlists with netlist-db

Tell CMake where netlist-db is, either its sources or the folder where it is installed:

```bash
cmake -S . -B build -DSGM_NETLIST_DB=path/to/netlist-db
```

**On the command line**, `subckt_match` then reads all SPICE files with netlist-db instead of its own small reader. The
options stay the same. `subckt_match --help` says which reader is built in.

**In C++**, link `sgm::netlist_db`. [demo/netlist_db.cpp](demo/netlist_db.cpp) is a complete program, which compares
netlist files on all cores.

```cpp
#include "sgm/matcher.h"
#include "sgm/netlist_db.h"

const spice::Deck deck = spice::parse_deck({"examples.sp"});
const spice::Netlist netlist = spice::build_netlist(deck, 0);

const sgm::NetlistDbReader reader;  // options, and files with more cells, can go in here
for (const auto& cell : reader.cells(deck, 0)) matcher.add_example(reader.flatten(netlist, cell));
```

If your program has elaborated a `spice::Circuit` anyway, `reader.flatten(circuit)` takes that. A project that contains
both with `add_subdirectory` adds netlist-db first; it does not need `SGM_NETLIST_DB`.

Both readers give the same circuits, and the tests compare them. But netlist-db follows HSPICE in everything, and the
small reader does not try to:

| | netlist-db | Small reader |
|---|---|---|
| Cells in another file | found if the file includes it, or with `--lib` | found in all files that were given |
| Values | all that HSPICE can compute, with model bins and `.option scale` | numbers and simple expressions |
| `.if` | only the branch that applies | all branches |
| `.lib` | opened. A missing file does not matter | not opened |
| Lines after `.end` | not read | read |
| T, U, W, S, B and P lines | closed boxes | ignored |
| `w=1e+06u` | 1e6: HSPICE ignores a unit after an exponent | 1 |

Reading is about as fast with both. Only circuits that load the models of a PDK take longer with netlist-db, about 7 ms
each for models of 3 MB, because it works through all of them for every circuit.

This was tested with netlist-db 0.4.10 (commit `fbfb357`), with GCC 13 and Clang 18. netlist-db needs CMake 3.16, and
does not compile with GCC 9.

## Compare gates, blocks or anything else

What the matcher does to a device follows from a table of types ([device_types.h](include/sgm/device_types.h)).
Transistors, resistors, capacitors, inductors and diodes are in it. A type that is not in the table is a closed box whose
pins are all different. Add your own types to say which pins are interchangeable:

```cpp
sgm::Options options;
options.types.add({"nand2", sgm::Behaviour::block, "aab"});   // two equal inputs and an output
options.types.alias("nch_svt_mac", "nmos");                   // another name for an NMOS
```

On the command line, the same is `--box nand2=aab--` ('-' = a pin that is not compared, here the supplies) and
`--map nch_svt_mac=nmos`. With this, gate-level and block-level netlists can be compared, too.

Pins with the same letter are interchangeable one by one. What only holds for groups of pins cannot be said, such as
that the two input pairs of an AOI22 may trade places. If that matters, compare the transistors inside.

## Use it on SPICE files

The small reader takes HSPICE, CDL and similar netlists: hierarchy, parameters, `.include`, `.global`, PDK macros called
with X. It is only an aid. For everything else that HSPICE can do, use netlist-db as described above.

Each `.subckt` is a circuit. The lines outside of any `.subckt` are one as well, with the name of the file, unless they
only call one of the others, like a test bench. Among the examples, cells that another example calls or includes are left
out; `--all-examples` takes them all.

To check that a circuit is read correctly, pick one that you know well:

```bash
build/subckt_match --examples ex --candidates cand --show my_sense_amp
```

This lists its supplies, device counts, inputs and outputs, and every branch. If something is wrong:

| You see | Add |
|---|---|
| "cells are called but defined nowhere" | `--lib folder_with_those_cells` |
| a transistor macro is taken for a box | `--map my_macro=nmos` |
| a supply is not recognised | `--power "vint*"` or `--ground "vneg*"` |
| many parasitic R and C from a layout | `--ignore-rc` |

## Check the accuracy on your own circuits

Write the answers that you are sure of into a CSV file with two columns, `candidate,example`. Use `none` for a candidate
that should match nothing. With `--truth answers.csv`, the tool prints the hit rate and every disagreement.

## How it works

First comes a clean-up: it merges fingers and units in series, ignores the order of drain and source, and drops dummies,
decaps and antenna diodes. Then every circuit is a graph with nets and devices as its nodes, and four questions are asked:

| Question | Method | How sure is the answer? |
|---|---|---|
| Is it the same circuit? | Graph isomorphism, by a canonical form | proven, for every graph |
| Is one inside the other? | Subgraph isomorphism | proven. If the search takes too long, a note says that it is not known |
| How much do they have in common? | Largest common subgraph, with an upper bound | the best that was found. The bound often proves that there can be no match |
| Do they do the same? | Equivalence of state machines | proven for ideal switches, for logic circuits of limited size |

1. **The same circuit.** Nodes that cannot be told apart by their surroundings form a class. Where that is not enough,
   one node after the other is singled out, and symmetries keep the number of attempts small. This is the method of
   nauty and similar tools. It gives equal circuits the same hash, so a candidate with a known topology is answered at
   once. No kind of graph is left out: symmetric ones and arrays with hundreds of thousands of devices work as well.
   Series stacks are also compared without regard to their order.
2. **One inside the other.** The search starts at the rarest device of the example and follows the wiring. When it gets
   stuck, it finds out which decision is to blame and goes back to that one (conflict-directed backjumping). If that
   does not lead to an answer soon, a second method takes over: it keeps the set of possible places for every node and
   removes what cannot be, until one place is left or none (constraint propagation, all-different constraints, symmetry
   breaking). An instance is found as it is in a real netlist, with pins tied together or to a supply, and with other
   devices on inner nets. If its pins are tied, some of its devices do nothing there, or the same as others. So the
   example is also looked for among the devices that the clean-up would drop. Series stacks count as a whole, so their
   order does not matter, and a dummy that is connected to the inside of a stack does not hide it.
3. **What they have in common.** The net map and the device map grow outwards from pairs of similar devices. Assignment
   problems with exact solutions improve them, and parts of them are taken back and grown again. Transistors in series
   take the order that fits best. Two bounds save most of the work: if they show that an example cannot reach the
   minimum score, it is skipped. To find a changed example in a large block, the search looks at every place where a
   device can be that cannot be missing: if 85% of the example are there, some of its devices must be. If there is no
   such place, then that is a proof.
4. **The same function.** Logic circuits are simulated with transistors as switches, through every state they can reach.
   The result is reduced to the smallest state machine and compared with those of the examples, whatever the order of
   the pins. So a transmission-gate XOR matches a static CMOS XOR, and one flip-flop another.

## Accuracy

`build/tests/sgm_benchmark --rounds 10` disguises circuits with known answers and asks for the right one of 27 examples:
other names, order, sizes and fingers, long channels made of units, added dummies and decaps.

| The candidate is | Cases | Right example listed | Right example first | Accepted (SAME, SAME FUNCTION or LIKELY) |
|---|---|---|---|---|
| an exact copy, disguised | 540 | 100% | 100% | 100%, all as SAME |
| a hand-made design variant | 640 | 100% | 98.4% | 72% |
| changed at random in 1 place | 270 | 99.6% | 99.6% | 90% |
| changed at random in 2 places | 270 | 96.7% | 96.3% | 71% |
| changed at random in 3 places | 270 | 93.0% | 91.9% | 54% |
| changed at random in 4 places | 270 | 91.9% | 91.9% | 34% |
| another design for the same job | 30 | 100% | 100% | 100%, all as SAME FUNCTION |
| a larger circuit with an example inside | 270 | 96.3% | 90.7% | 0%, but in REVIEW |
| the same, and the example is changed in 1 place | 270 | 89.3% | 77.8% | 0%, but in REVIEW |
| the same, and the example is changed in 2 places | 270 | 89.3% | 64.4% | 0%, but in REVIEW |
| a cell of a top netlist | 170 | 100% | 88.2% | 41% |
| not related to any example | 750 | | | 0% |

None of the 4,020 candidates was accepted for a wrong example. Related circuits that are not accepted end up in REVIEW,
rarely in NO MATCH. Of the unrelated ones, 85% end up in NO MATCH, and the rest in REVIEW, mostly because they share a
part with an example, such as a latch or a current mirror. In 7% of the last two rows, an example is listed that has
nothing to do with the candidate.

A larger circuit can contain several examples, so the right one need not come first there. What is missing from the
lists are small circuits, nearly always one of five: an OAI21, an XOR, an SRAM cell, a level shifter and a word line
driver of 3 transistors. A few changes leave little of them, and a changed gate looks like any other gate. In a larger
circuit, an unchanged OAI21 is only named in a note, because it is as common as an inverter there.

These are textbook circuits written for this test, not production netlists. Expect other numbers on yours, and measure
them as described above.

The parts are tested against independent answers: the search against brute force on small circuits, the function
comparison against truth tables and state tables of random logic, and every reported map by switching the transistors of
both circuits at random.

## Speed

Measured with 4 threads on 4 cores of a 2.1 GHz Xeon. The circuits in the first three rows have about 16 devices:

| Task | Speed |
|---|---|
| 27 examples, all candidates different | about 80 candidates per second |
| 200 examples, all candidates different | about 20 candidates per second |
| 27 examples, candidates are renamed copies of 124 circuits | about 30,000 candidates per second |
| 19 examples in a DRAM bank, whose largest block has 528,000 devices | 7 s, 1.7 GB of memory |
| 19 examples in a test chip with 659 cells and 7.7 million devices | 1 min 25 s, 3.6 GB of memory |
| the same, with `--only same same-function contains` | 59 s |
| the same, with `--only same same-function` | 36 s |

Large cells take most of the time and memory: about 2 kB per device while a cell is compared, and each thread has its
own. With fewer `--threads`, it needs less. 20,000 different small candidates needed 44 MB.

## Limits

- The function is compared for logic circuits only: up to 8 inputs and 400 devices, transistors as ideal switches, no
  delays. It says nothing about analog circuits, pulse generators and plain buffers. Those are compared by their wiring.
- The search for the best alignment is a heuristic. A score can be a little lower than the best possible one, and a
  changed example can be overlooked in a large block.
- Whether an example is inside a large irregular circuit can stay undecided. A note says so then: "the search budget did
  not suffice". `--effort 10` searches ten times as long.
- Expect only SAME, SAME FUNCTION and CONTAINS for circuits with fewer than about 6 transistors. They resemble too many
  things for more.
- Pairs with more than 2,000 x 2,000 devices get no score, and a note says so, unless the bound shows that there is
  nothing to score. The exact answers have no such limit. `--max-devices` changes it; the time grows with the product.
- An example can be drawn in another style and have tied pins at the same time. But if another device that does
  something is connected to the inside of one series stack, and a second stack has another order, that is no longer
  proven. It is usually reported as CONTAINS VARIANT.
- If very many devices that do nothing are connected to the same stacks, not every choice of leaving some of them out is
  tried.
- A netlist without a `.subckt` line does not say which nets are pins. They are guessed then. Write a `.subckt` line
  around it for a reliable answer.
- W/L does not affect the score. It decides between examples with the same score, and is shown in the report.
- Which nets are pins of a circuit is not compared.
- Supplies without a telling name are recognised by the wells tied to them. If there are none either, name them.

## Files

| Folder | Content |
|---|---|
| `include/sgm/` | the interface: `matcher.h`, `circuit.h`, `device_types.h`, `json.h`, `spice.h`, `netlist_db.h` |
| `src/` | the matcher |
| `spice/` | the small SPICE reader, a library of its own |
| `netlist_db/` | the bridge to netlist-db, a library of its own |
| `app/` | the command-line tool |
| `.claude/skills/` | the skill for Claude Code |
| `demo/` | examples, candidates, answer key, result, and two programs that use the library |
| `tests/` | tests and benchmark, with the circuits they use |
