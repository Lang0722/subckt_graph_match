---
name: match-top-netlist
description: Finds which cells of a top-level SPICE/CDL/HSPICE netlist have the same or a similar topology as example subcircuits. Extracts every .subckt with netlist-db, scores each against the examples with subckt_match, accepts the sure matches, and has subagents double-check the uncertain ones to rule out false matches. Use this whenever the user has a top netlist (or chip, block or full-custom netlist) and example, reference or golden cells and asks to find, locate, identify, annotate or match circuits in it, such as "where are the sense amps in top.sp", "which subckts look like this OTA" or "find cells similar to these", even if they do not mention graph matching or this repository.
---

# Match a top netlist against example cells

The matcher finds and scores candidates by graph algorithms: it is exhaustive, and its proofs are reliable. What it
cannot judge is whether a partial likeness means anything. So sure matches go straight to the result, and only the rest
is read by subagents.

```
top netlist ─ netlist-db ─> cells ─ subckt_match ─> pairs (cell, example) ─┬─ sure ──────────────────────┐
examples ────────────────────────────────┘                                 └─ unsure ─> subagents review ─┴─> merge ─> post-process (empty) ─> results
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

## 2. Extract, match and sort

```bash
python3 SKILL/scripts/pipeline.py prepare --top TOP.sp --examples EXAMPLES... --out match-out/NAME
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
below a score of 65. If the user wants to look further down, `-- --min-score 55` sends more pairs to the review.

How pairs are sorted:

- **sure**: proven to be the same circuit, proven to do the same without a condition, or LIKELY (score of 85 or more with a clear lead).
- **review**: everything else. That includes an example that is proven to be *inside* a cell: three transistors of a word
  line driver are also found in many a sense amplifier, where they mean nothing.
- **inherited** and **twin**: a cell that only calls a matching cell, and copies of a cell under other names. They take
  over the verdict of the original, so nobody reviews them twice.

## 3. Review the unsure pairs with subagents

Skip this if there are 0 batches. Otherwise start one subagent per `review/batch_NN.md`, all in one message so that they
run in parallel, at most 8 at a time. For more than about 20 batches, tell the user the number first, and offer
a larger `--batch-size` or `-- --only same same-function contains`, which leaves likenesses out.

Give each subagent this prompt, with full paths, and nothing about what you expect. Its value is an independent look:

```
Review circuit matches. Read SKILL/references/review.md first, then do what it says for the batch
OUT/review/batch_NN.md. Write your verdicts to OUT/review/verdicts/batch_NN.json. Report in one line when you are done.
```

If you cannot start subagents, review the batches yourself by the same instructions, and say so in the summary.

## 4. Merge

```bash
python3 SKILL/scripts/pipeline.py merge --out match-out/NAME
```

If a verdict is missing or malformed, it stops with exit code 3 and names the batch. Have that batch reviewed again
rather than write the verdict yourself to get past the check. For pairs that come back `unsure`, one more subagent with a
fresh look often settles it, if there are only a few; otherwise leave them, the user decides.

Writes `results.md` (to read), `results.csv` and `results.json` (all pairs, also the ones ruled out, with reasons).

## 5. Post-process

Empty for now. `merge` passes the results through `postprocess()` in `scripts/postprocess.py`, which returns them
unchanged. Later steps belong there.

## 6. Tell the user

Lead with the answer: for each example, the cells that match and how (same, same function, variant, contains). Keep what
was proven by the matcher apart from what a subagent judged. Then name what is still open: unsure pairs, open
questions of the matcher, cells that were not compared, closed boxes. Of the pairs that were ruled out, give the number,
and only the closest calls by name. Link `results.md`, and `match.html` for the wiring of each match; both are in the output
folder.
