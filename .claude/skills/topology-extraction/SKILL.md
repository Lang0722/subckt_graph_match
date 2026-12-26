---
name: topology-extraction
description: Finds which cells of a top-level SPICE/CDL/HSPICE netlist have the same or a similar topology as example subcircuits. Extracts every .subckt with netlist-db and matches it against the examples by graph matching with subckt_match. Only the few suspects that the matcher cannot settle get a second look. Use this whenever the user has a top netlist (or chip, block or full-custom netlist) and example, reference or golden cells and asks to find, locate, identify, annotate or match circuits in it, such as "where are the sense amps in top.sp", "which subckts look like this OTA" or "find cells similar to these", even if they do not mention graph matching or this repository.
---

# Topology extraction: match a top netlist against example cells

Graph matching does the work and gives the answer. It is exhaustive, its proofs are reliable, and its results are complete
without any review. The review by a language model is a backup for the few pairs that the matcher itself leaves open. So do
not look for matches yourself, do not review what the matcher decided, and start no other agents.

```
top netlist ─ netlist-db ─> cells ─ subckt_match with the examples ─> results ─> post-process (empty)
                                                                      └─ suspects only ─ one reviewer ─ merge ─┘
```

You need two inputs: the top netlist, and one or more files or folders with example subcircuits. Ask if one is missing.
In the commands, `SKILL` is the folder of this file. Run them from anywhere.

## 1. Set up

```bash
bash SKILL/scripts/setup.sh
```

Builds the tools into `build-skill/` of the repository. The first time takes a minute or two, later it returns at once.
It looks for the netlist-db sources next to the repository and clones them if they are not there; `NETLIST_DB=path`
names another place.

## 2. Match

```bash
python3 SKILL/scripts/pipeline.py run --top TOP.sp --examples EXAMPLES... --out match-out/NAME
```

`match-out/` in the repository is ignored by git, which suits netlists that must not be published. Options of
`subckt_match` go after ` -- `, at the very end. Read the output before you go on, because a netlist that was read
wrongly gives results that look fine:

| The output says | Do |
|---|---|
| missing files, or cells that are called but defined nowhere | find their file, repeat with `-- --lib FILE` |
| many more R and C than transistors | an extracted netlist: repeat with `-- --ignore-rc` |
| a cell that should be a transistor is a closed box | `-- --map nch_mac=nmos` |
| supplies with unusual names | `-- --power "vint*" --ground "vneg*"` |
| cells have an open question | repeat with `-- --effort 10` if these cells matter |

`--force` replaces the results of an earlier run in the same folder, verdicts included. The matcher lists no likeness
below a score of 65. If the user wants to look further down, `-- --min-score 55` lists more, and leaves more suspects.

This already writes the results: `results.md` (to read), `results.csv` and `results.json` (every pair of a cell and an
example, with the reason). Each pair is one of these:

- **accepted**: proven to be the same, to do the same or to have the example inside, or LIKELY (a score of 85 or more with a
  clear lead). A cell that only calls a matching cell follows from that one.
- **inside**: the example is proven to be in the cell, but the cell as a whole is closer to another example, such as the OTA
  in an op-amp. Listed separately, because tiny examples are also inside many cells by chance.
- **ruled_out**: the cell is clearly closer to another example, or less than half of the example is there.
- **suspect**: the cell is close to no example for certain, and this is its best one, or as good as that one. Copies of a
  cell are one suspect.

## 3. Review the suspects

Skip this step if there are none, or if the user only wants the matcher's answer. Otherwise start **one** subagent for all
files with suspects. One is enough, because there are few, and it can go through the files one after the other:

```
Review circuit matches. Read SKILL/references/review.md first, then do what it says for these files, one after the other:
OUT/review/suspects_01.md, ... Write the verdicts for each file to the path at its top. Report in one line when you are done.
```

Give full paths, and do not say what you expect. If there are more than about 50 suspects, give the user the matcher's
results first, and ask whether they want them reviewed. If you cannot start a subagent, review the suspects yourself by
the same instructions.

## 4. Merge

```bash
python3 SKILL/scripts/pipeline.py merge --out match-out/NAME
```

Writes the same results again, with the verdicts on the suspects. The review cannot change what the matcher decided. A
suspect whose verdict is missing, malformed or `unsure` stays a suspect, and a warning names it. That is no
reason to start over: the results are valid without it. Never write a verdict yourself to close a gap.

## 5. Post-process

Empty for now. All results pass through `postprocess()` in `scripts/postprocess.py`, which returns them unchanged. Later
steps belong there.

## 6. Tell the user

Lead with the matcher's answer: for each example, the cells that match and how (same, same function, variant, contains).
If suspects were reviewed, say in a line which ones that added, and that this is a judgement, not a proof. Then name what
is still open: suspects, open questions of the matcher, cells that were not compared, closed boxes. Link `results.md`, and
`match.html` for the wiring of each match; both are in the output folder.
