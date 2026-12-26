#!/usr/bin/env python3
"""Finds the cells of a top netlist that have the topology of an example, by graph matching.

    pipeline.py run --top top.sp --examples ex.sp --out DIR [-- options of subckt_match]
        1. netlist-db extracts every subcircuit definition   -> DIR/cells.jsonl, DIR/cells/
        2. subckt_match compares them with the examples      -> DIR/match.json, match.csv, match.html, match.log
        3. the matcher's answer is written                   -> DIR/results.md, results.csv, results.json
        4. the suspects, if any, are written for a reviewer  -> DIR/review/suspects_NN.md
    pipeline.py merge --out DIR
        5. writes the results again, with the verdicts on the suspects (DIR/review/verdicts/suspects_NN.json)

The results are complete after `run`. A review can only settle suspects: it never changes what the matcher decided, and a
suspect without a valid verdict stays a suspect. A pair is one cell and one example. Every pair that the matcher lists ends
up in the results.
"""
import argparse
import csv
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(os.environ.get("SGM_ROOT") or Path(__file__).resolve().parents[4])
MATCHER = ROOT / "build-skill" / "subckt_match"
QUERY = ROOT / "build-skill" / "spice_query"

ALL = "1000000000"  # a page that holds everything
VERDICTS = ("match", "no_match", "unsure")
RELATIONS = ("same", "same_function", "variant", "contains", "contains_variant", "none")
MARGIN = 5               # points. An example this close to the best one of a cell is as good: Options::margin
FEW_DEVICES = 6          # an example with fewer is found by chance in many cells, see the limits in README.md
MOST_EXTRA = 60          # devices of the cell around the shared part that a packet shows
MOST_TWIN_DEVICES = 2000  # larger cells are not compared with each other


def fail(text, code=1):
    print("pipeline: " + text, file=sys.stderr)
    sys.exit(code)


def write_json(path, value):
    path.write_text(json.dumps(value, indent=1) + "\n")


# -- 1. extraction -----------------------------------------------------------------------------------------------------

def ask(top, questions):
    """Yields one answer of netlist-db per question."""
    with tempfile.TemporaryFile("w+") as file:
        file.write("".join("\t".join(q) + "\n" for q in questions))
        file.seek(0)
        with subprocess.Popen([str(QUERY), str(top)], stdin=file, stdout=subprocess.PIPE, text=True,
                              errors="replace") as process:
            for line in process.stdout:
                yield json.loads(line)


def extract(top, out):
    """Every definition with its text. Returns {cell name in lower case: {"name", "file", "calls": {instance: cell}}}."""
    loaded, summary, listed, errors = ask(top, [("load",), ("summary",), ("list_subckts", "", "name", ALL, ""),
                                                ("diagnostics", "error", "5", "")])
    for answer in (loaded, summary, listed):
        if "error" in answer:
            fail(f"netlist-db cannot read {top}: {answer['error']['message']}")
    names = [row["name"] for row in listed["items"]]
    if not names:
        fail(f"there is no .subckt in {top}")

    folder = out / "cells"
    folder.mkdir()
    cells, used = {}, set()
    questions = [(q, name, ALL, "") for name in names for q in ("subckt_info", "subckt_text")]
    answers = ask(top, questions)
    with open(out / "cells.jsonl", "w") as index:
        for name in names:
            info, text = next(answers), next(answers)
            if "error" in info or "error" in text:
                problem = (info.get("error") or text.get("error"))["message"]
                print(f"  cell {name}: {problem}")
                continue
            stem = re.sub(r"[^\w.-]", "_", name)[:120].lower()
            while stem in used:
                stem += "_"
            used.add(stem)
            (folder / (stem + ".sp")).write_text("\n".join(text["lines"]["items"]) + "\n")
            calls = {e["name"].lower(): e["callee"].lower() for e in info["elements"]["items"] if e.get("callee")}
            cell = {"name": name, "file": f"{info['loc']['file']}:{info['loc']['line']}", "text": f"cells/{stem}.sp",
                    "ports": info["ports"], "devices": {d["type"]: d["count"] for d in info["devices_by_type"]},
                    "calls": calls}
            index.write(json.dumps(cell) + "\n")
            cells[name.lower()] = cell
    # Cells that are defined nowhere are left to the matcher: it knows which of them are transistors of a PDK.
    files = summary["missing"]["files"]
    if files or summary["errors"]:
        print(f"  WARNING: netlist-db reports {summary['errors']} errors and {files} missing files")
        for e in errors.get("items", []):
            print(f"    {(e.get('loc') or {}).get('file', '')}:{(e.get('loc') or {}).get('line', '')} {e['message']}")
    return cells


# -- 2. matching -------------------------------------------------------------------------------------------------------

def match(top, examples, out, options):
    command = [str(MATCHER), "--examples", *examples, "--candidates", str(top), "--json", str(out / "match.json"),
               "--csv", str(out / "match.csv"), "--html", str(out / "match.html"), *options]
    with open(out / "match.log", "w") as log:
        code = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT).returncode
    log = (out / "match.log").read_text(errors="replace")
    if code != 0:
        fail(f"subckt_match failed:\n{log[-3000:]}")
    # The summary, the warnings and the notes. They say what was not compared, or only as a closed box.
    print(log[log.rfind("\nSUMMARY"):].strip())
    with open(out / "match.json") as lines:
        return [json.loads(line) for line in lines]


def circuits(kind, paths, options, wanted):
    """The flat circuits that `wanted` names as (name, source). They are read one by one, because the ones around them can
    have a million devices."""
    library, keep = [], False
    for word in options:  # only what changes how a netlist is read
        if word.startswith("--"):
            keep = word.split("=")[0] in ("--lib", "--map", "--box", "--power", "--ground", "--all-examples")
        if keep:
            library.append(word)
    names = {name for name, _ in wanted}
    found = {}
    read, write = os.pipe()
    process = subprocess.Popen([str(MATCHER), kind, *paths, *library, "--export", f"/dev/fd/{write}"], pass_fds=(write,),
                               stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    os.close(write)
    decoder = json.JSONDecoder()
    with os.fdopen(read, errors="replace") as lines:
        for line in lines:
            start = line.index(":") + 1
            name, _ = decoder.raw_decode(line, start + (line[start] == " "))
            if names and name not in names:
                continue
            circuit = json.loads(line)
            key = (circuit["name"], circuit.get("source", ""))
            if not wanted or key in wanted:
                found[key] = circuit
    problems = process.stderr.read()
    if process.wait() != 0:
        fail("subckt_match --export failed: " + problems)
    return found


# -- 3. triage ---------------------------------------------------------------------------------------------------------

def judge(r, m, rank):
    """What the matcher says about a pair, and why: accepted, suspect, inside or ruled_out."""
    best = r["matches"][0]
    settled = r["status"] in ("SAME", "SAME FUNCTION", "LIKELY")
    if m["verdict"] in ("IDENTICAL", "EQUIVALENT") and not m["np_swapped"]:
        return "accepted", "proven to be the same circuit"
    if m["same_function"]:
        conditions = [n for n in m["notes"] if "is inverted" in n or "are always opposite" in n]
        return "accepted", "; ".join(["proven to do the same", *conditions])
    if settled and rank == 1:
        return "accepted", "high score, and a clear lead over the other examples"
    if settled or best["score"] - m["score"] > MARGIN:  # it is not what the cell is
        if m["verdict"] == "CONTAINS":
            return "inside", f"proven to be inside, but the cell as a whole is closer to {best['example']}"
        return "ruled_out", f"the cell is closer to {best['example']}"
    if m["verdict"] == "CONTAINS" and not m["np_swapped"] and not m["notes"] and len(m["device_map"]) >= FEW_DEVICES:
        return "accepted", "proven to be inside, unchanged"
    if m["example_found"] < 0.5:
        return "ruled_out", "less than half of the example is there"
    return "suspect", "the matcher cannot tell"


def relation_of(m):
    if m["verdict"] in ("IDENTICAL", "EQUIVALENT"):
        return "variant" if m["np_swapped"] else "same"
    if m["same_function"]:
        return "same_function"
    return {"CONTAINS": "contains", "CONTAINS VARIANT": "contains_variant"}.get(m["verdict"], "variant")


def triage(results):
    pairs = []
    for r in results:
        for rank, m in enumerate(r["matches"], 1):
            decision, reason = judge(r, m, rank)
            pairs.append({"id": f"P{len(pairs) + 1:04}", "cell": r["candidate"], "file": r["file"], "example": m["example"],
                          "route": "matcher", "decision": decision, "reason": reason, "status": r["status"], "rank": rank,
                          "relation": relation_of(m), "devices": r["devices"], "match": m})
    return pairs


def is_open(p):
    return p["route"] == "matcher" and p["decision"] == "suspect"


def inherit(pairs, cells):
    """If the shared part lies in one instance, the match belongs to the cell that is called there. If that one has the same
    match, its verdict holds for the caller, too, and all the way up."""
    by_name = defaultdict(list)
    for p in pairs:
        by_name[p["cell"].lower(), p["example"], p["match"]["np_swapped"]].append(p)
    for p in pairs:
        if p["status"] != "REVIEW" or p["match"]["verdict"] not in ("CONTAINS", "CONTAINS VARIANT", "SIMILAR"):
            continue
        paths = [name.lower().split(".") for _, group in p["match"]["device_map"] for name in group]
        cell, prefix = p["cell"].lower(), []
        while paths and all(len(x) > len(prefix) + 1 and x[len(prefix)] == paths[0][len(prefix)] for x in paths):
            prefix.append(paths[0][len(prefix)])
            cell = cells.get(cell, {"calls": {}})["calls"].get(prefix[-1])
            if cell is None:
                break
            inner = by_name[cell, p["example"], p["match"]["np_swapped"]]
            if len(inner) == 1 and abs(inner[0]["match"]["example_found"] - p["match"]["example_found"]) < 0.02:
                p.update(route="inherited", source=inner[0]["id"], instance=".".join(prefix))
                break


def shape(circuit):
    """A hash of the wiring without names. Drain and source are the same thing."""
    nets = defaultdict(list)
    for i, d in enumerate(circuit["devices"]):
        for k, net in enumerate(d["pins"]):
            nets[net].append((i, "s" if d["type"] in ("nmos", "pmos") and k in (0, 2) else str(k)))
    ports = set(circuit.get("ports", []))

    def digest(*parts):
        return hashlib.blake2b(repr(parts).encode(), digest_size=8).hexdigest()
    color = {net: digest(net in ports) for net in nets}
    pins = [[None] * len(d["pins"]) for d in circuit["devices"]]
    for net, ends in nets.items():
        for i, k in ends:
            pins[i][pins[i].index(None)] = (k, net)
    for _ in range(8):
        device = [digest(d["type"], sorted((k, color[net]) for k, net in p)) for d, p in zip(circuit["devices"], pins)]
        color = {net: digest(color[net], sorted((k, device[i]) for i, k in ends)) for net, ends in nets.items()}
    return digest(sorted(color.values()), sorted(d["type"] for d in circuit["devices"]))


def find_twins(pairs, flat):
    """Copies of a cell under other names, as every chip has them, are one suspect."""
    first, shapes = {}, {}
    for p in pairs:
        key = (p["cell"], p["file"])
        if not is_open(p) or key not in flat or p["devices"] > MOST_TWIN_DEVICES:
            continue
        if key not in shapes:
            shapes[key] = shape(flat[key])
        m = p["match"]
        twin = first.setdefault((shapes[key], p["example"], m["verdict"], m["np_swapped"], m["score"], m["example_found"]), p)
        if twin is not p:
            p.update(route="twin", source=twin["id"])


# -- 4. packets for the reviewer ---------------------------------------------------------------------------------------

def line_of(device):
    size = f"  size {device['size']:.3g}" if "size" in device else ""
    return f"{device['name']} {device['type']} ({' '.join(device['pins'])}){size}"


def lines_of(circuit):
    return ["  " + line_of(d) for d in circuit["devices"]]


def packet(p, example, cell, texts):
    m = p["match"]
    out = [f"### {p['id']}: cell `{p['cell']}` against example `{p['example']}`", "",
           f"- matcher: {m['verdict']}{' with NMOS and PMOS exchanged' if m['np_swapped'] else ''}, score {m['score']}, "
           f"{100 * m['example_found']:.0f}% of the example found, {100 * m['candidate_explained']:.0f}% of the cell explained",
           f"- cell: {p['devices']} devices after clean-up, from {p['file']}"
           + (f", text in {texts[p['cell'].lower()]}" if p["cell"].lower() in texts else "")]
    if cell:
        out.append("- ports of the cell: " + " ".join(cell.get("ports", [])))
    out += ["- note: " + n for n in m["notes"]]
    out += ["", "Nets, example = cell: " + ", ".join(f"{x} = {y}" for x, y in m["net_map"].items())]
    of_example = {d["name"]: d for d in example["devices"]} if example else {}
    of_cell = {d["name"]: d for d in cell["devices"]} if cell else {}

    def show(table, names):
        return " + ".join(line_of(table[n]) if n in table else n for n in names[:4]) + (" + ..." if len(names) > 4 else "")
    out += ["", "Devices, example = cell:"] + [f"  {show(of_example, x)}  =  {show(of_cell, y)}" for x, y in m["device_map"]]
    if m["rewired"]:
        out += ["", "Connected differently:"] + ["  " + r for r in m["rewired"]]
    if m["missing"]:
        out += ["", "In the example only:"] + ["  " + show(of_example, g["devices"]) for g in m["missing"]]
    if m["extra"]:
        # Those at the shared part first. A net with many devices, such as a supply, says little about that.
        degree = Counter(net for d in of_cell.values() for net in set(d["pins"]))
        shared = set(m["net_map"].values())

        def distance(group):
            nets = {net for n in group["devices"] if n in of_cell for net in of_cell[n]["pins"]} & shared
            return min((degree[net] for net in nets), default=1 << 60)
        extra = sorted(m["extra"], key=distance)
        out += ["", "In the cell only" + (f" (the {MOST_EXTRA} closest of {len(extra)}):" if len(extra) > MOST_EXTRA else ":")]
        out += ["  " + show(of_cell, g["devices"]) for g in extra[:MOST_EXTRA]]
    return "\n".join(out) + "\n"


def write_batches(pairs, examples, flat, cells, out, size):
    """Pairs with the same example stand together, so that the reviewer has to understand few examples."""
    todo = sorted((p for p in pairs if is_open(p)), key=lambda p: (p["example"], -p["match"]["score"]))
    by_name = {name: circuit for (name, _), circuit in examples.items()}
    texts = {name: str(out / cell["text"]) for name, cell in cells.items()}
    (out / "review" / "verdicts").mkdir(parents=True)
    batches = [todo[i:i + size] for i in range(0, len(todo), size)]
    for number, batch in enumerate(batches, 1):
        name = f"suspects_{number:02}"
        text = [f"# {name}: {len(batch)} suspects", "",
                f"Write the verdicts to: {out / 'review' / 'verdicts' / (name + '.json')}",
                "Device lines: name type (drain gate source bulk) for transistors. `x1.mn` is device mn in instance x1.", ""]
        seen = set()
        for p in batch:
            example = by_name.get(p["example"])
            if p["example"] not in seen:
                seen.add(p["example"])
                text.append(f"## Example `{p['example']}`\n")
                if example:
                    text += [f"From {example.get('source', '?')}, ports: {' '.join(example.get('ports', []))}", "",
                             *lines_of(example), ""]
            text.append(packet(p, example, flat.get((p["cell"], p["file"])), texts))
            p["batch"] = name
        (out / "review" / (name + ".md")).write_text("\n".join(text))
    return batches


def run(args, options):
    for tool in (MATCHER, QUERY):
        if not tool.exists():
            fail(f"{tool} is missing. Run setup.sh first")
    top = Path(args.top).resolve()
    paths = [str(Path(e).resolve()) for e in args.examples]
    for path in [str(top), *paths]:
        if not Path(path).exists():
            fail(f"{path} does not exist")
    out = Path(args.out).resolve()
    if out.exists() and any(out.iterdir()):
        if not args.force:
            fail(f"{out} is not empty. Choose another folder, or --force to replace the results in it")
        if not (out / "pairs.json").exists() and not (out / "cells.jsonl").exists():
            fail(f"{out} does not hold results of this tool, so it is not replaced")
        shutil.rmtree(out)
    out.mkdir(parents=True, exist_ok=True)

    print(f"1. extracting the cells of {top}", flush=True)
    cells = extract(top, out)
    print(f"  {len(cells)} definitions in {out / 'cells'}")
    print("2. matching", flush=True)
    results = match(top, paths, out, options)

    pairs = triage(results)
    inherit(pairs, cells)
    review = {(p["cell"], p["file"]) for p in pairs if is_open(p)}
    batches = []
    if review:
        examples = circuits("--examples", paths, options, set())
        twice = [n for n, k in Counter(name for name, _ in examples).items() if k > 1]
        if twice:
            print("  WARNING: several examples have the same name, so their matches cannot be told apart: " + ", ".join(twice))
        flat = circuits("--candidates", [str(top)], options, review)
        find_twins(pairs, flat)
        batches = write_batches(pairs, examples, flat, cells, out, args.batch_size)

    # What the matcher did not settle must not look like "no match".
    hint = re.compile("budget did not suffice|too large to be scored")
    undecided = [{"cell": r["candidate"], "notes": r["notes"]} for r in results
                 if (r["status"] == "REVIEW" and not r["matches"]) or any(hint.search(n) for n in r["notes"])]
    compared = {r["candidate"].lower() for r in results}
    # Asked for some types of matches only, the matcher does not list the others.
    skipped = [] if {"--only", "--except"} & set(options) else [c["name"] for n, c in cells.items() if n not in compared]
    for p in pairs:  # as long as the cell is large, and match.json has it
        del p["match"]["extra"]
    write_json(out / "pairs.json", {"top": str(top), "examples": paths, "options": options, "definitions": len(cells),
                                    "compared": len(results), "undecided": undecided, "not_compared": skipped,
                                    "pairs": pairs})
    if undecided:
        print(f"  {len(undecided)} cells have an open question: " + ", ".join(u["cell"] for u in undecided[:10]))
    if skipped:
        print(f"  {len(skipped)} cells were not compared: " + ", ".join(skipped[:10]))
    print("3. the matcher's answer, in pairs of a cell and an example")
    write_results(out, {})
    if batches:
        print(f"4. {sum(len(b) for b in batches)} suspects for a review: "
              + ", ".join(str(out / "review" / f"suspects_{n:02}.md") for n in range(1, len(batches) + 1)))
    else:
        print("4. no suspects, so there is nothing to review")


# -- 5. results --------------------------------------------------------------------------------------------------------

def read_verdicts(pairs, out):
    """Returns {id: verdict} and a list of what is wrong with the files."""
    known = {p["id"]: p for p in pairs if is_open(p)}
    verdicts, problems = {}, []
    for path in sorted((out / "review" / "verdicts").glob("*.json")):
        try:
            entries = json.loads(path.read_text())
            if not isinstance(entries, list):
                raise ValueError("not a list")
        except ValueError as e:
            problems.append(f"{path.name}: {e}")
            continue
        for e in entries:
            name = e.get("id") if isinstance(e, dict) else None
            if name not in known or known[name]["batch"] != path.stem:
                problems.append(f"{path.name}: {name} is not a pair of this batch")
            elif name in verdicts:
                problems.append(f"{path.name}: {name} has two verdicts")
            elif e.get("verdict") not in VERDICTS or e.get("relation") not in RELATIONS or not e.get("reason"):
                problems.append(f"{path.name}: {name} needs a verdict of {VERDICTS}, a relation of {RELATIONS}, and a reason")
            elif (e["verdict"] == "no_match") != (e["relation"] == "none") and e["verdict"] != "unsure":
                problems.append(f"{path.name}: {name} says {e['verdict']}, but the relation is {e['relation']}")
            else:
                verdicts[name] = e
    without = [p for n, p in known.items() if n not in verdicts]
    for batch in sorted({p["batch"] for p in without}):
        problems.append(f"{batch}: no valid verdict for " + ", ".join(p["id"] for p in without if p["batch"] == batch))
    return verdicts, problems


def decide(pairs, verdicts):
    by_id, done = {p["id"]: p for p in pairs}, {}

    def result(p):
        if p["id"] in done:
            return done[p["id"]]
        decision, by, relation, reason = p["decision"], p["route"], p["relation"], p["reason"]
        if p["id"] in verdicts:
            v, by = verdicts[p["id"]], "review"
            decision = {"match": "accepted", "no_match": "ruled_out", "unsure": "suspect"}[v["verdict"]]
            relation, reason = v["relation"], v["reason"]
        elif by != "matcher":
            origin = result(by_id[p["source"]])
            decision, relation = origin["decision"], origin["relation"]
            if by == "twin":
                reason = f"the same wiring as {origin['cell']}: {origin['reason']}"
            else:
                reason = f"inside, as {p['instance']} = {origin['cell']}"
                if decision == "accepted":
                    relation = "contains_variant" if relation in ("variant", "contains_variant") else "contains"
        m = p["match"]
        done[p["id"]] = {"id": p["id"], "cell": p["cell"], "example": p["example"], "decision": decision, "decided_by": by,
                         "relation": relation, "reason": reason, "score": m["score"], "matcher_status": p["status"],
                         "matcher_verdict": m["verdict"], "np_swapped": m["np_swapped"],
                         "example_found": m["example_found"], "candidate_explained": m["candidate_explained"],
                         "devices": p["devices"], "file": p["file"], "source": p.get("source"),
                         "instance": p.get("instance"), "net_map": m["net_map"], "notes": m["notes"]}
        return done[p["id"]]
    return [result(p) for p in pairs]


def write_markdown(path, results):
    def cell(text):
        return str(text).replace("|", "\\|").replace("\n", " ")

    def table(pairs, head, row):
        return ["| " + " | ".join(head) + " |", "|" + "---|" * len(head),
                *("| " + " | ".join(cell(x) for x in row(p)) + " |" for p in pairs), ""]
    pairs = results["pairs"]
    count = Counter(p["decision"] for p in pairs)
    out = ["# Cells with the topology of an example", "", f"Top netlist: `{results['top']}`, {results['compared']} cells compared.",
           "", f"**{count['accepted']} matches**, {count['suspect']} suspects left open, {count['inside']} examples inside a cell "
           f"that is closer to another one, {count['ruled_out']} ruled out.", "", "## Matches by example", ""]
    accepted = defaultdict(list)
    for p in pairs:
        if p["decision"] == "accepted":
            accepted[p["example"]].append(p)
    for example, found in sorted(accepted.items()):
        own = sorted((p for p in found if p["decided_by"] != "inherited"), key=lambda p: -p["score"])
        out += [f"### {example}", ""] + table(own, ("Cell", "Relation", "Score", "Decided by", "Why"), lambda p: (
            f"`{p['cell']}`", p["relation"].replace("_", " "), f"{p['score']:.1f}", p["decided_by"], p["reason"]))
        callers = [f"`{p['cell']}` ({p['reason'][len('inside, as '):]})" for p in found if p["decided_by"] == "inherited"]
        if callers:
            out += ["Also in cells that call them, with one of the places: " + ", ".join(callers), ""]
    if not accepted:
        out += ["None.", ""]
    for decision, title in (("suspect", "Suspects: not settled"), ("ruled_out", "Suspects that the review ruled out")):
        some = sorted((p for p in pairs if p["decision"] == decision and (decision == "suspect" or p["decided_by"] == "review")),
                      key=lambda p: -p["score"])
        if some:
            out += [f"## {title}", ""] + table(some, ("Cell", "Example", "Score", "Matcher said", "Why"), lambda p: (
                f"`{p['cell']}`", p["example"], f"{p['score']:.1f}", p["matcher_verdict"], p["reason"]))
    inside = defaultdict(list)
    for p in pairs:
        if p["decision"] == "inside":
            inside[p["example"]].append(f"`{p['cell']}`")
    if inside:
        out += ["## Also inside other cells", "", "Proven to be there, but these cells are closer to another example. Small "
                "examples are often there by chance.", ""]
        out += [f"- {example}: {', '.join(found)}" for example, found in sorted(inside.items())] + [""]
    if results["undecided"]:
        out += ["## Open questions of the matcher", "", "The search was too large to settle these:", ""]
        out += [f"- `{u['cell']}`: {'; '.join(u['notes'])}" for u in results["undecided"]] + [""]
    if results["not_compared"]:
        out += ["## Not compared", "", "Cells without devices, too large, or with a problem, see match.log: "
                + ", ".join(f"`{n}`" for n in results["not_compared"]), ""]
    path.write_text("\n".join(out))


def write_results(out, verdicts):
    data = json.loads((out / "pairs.json").read_text())
    from postprocess import postprocess
    results = postprocess({**{k: data[k] for k in ("top", "examples", "options", "definitions", "compared", "undecided",
                                                   "not_compared")}, "pairs": decide(data["pairs"], verdicts)})
    write_json(out / "results.json", results)
    columns = ("cell", "example", "decision", "decided_by", "relation", "score", "matcher_status", "matcher_verdict",
               "np_swapped", "example_found", "candidate_explained", "devices", "instance", "reason", "file")
    with open(out / "results.csv", "w", newline="") as file:
        writer = csv.DictWriter(file, columns, extrasaction="ignore")
        writer.writeheader()
        writer.writerows(results["pairs"])
    write_markdown(out / "results.md", results)
    count = Counter((p["decision"], p["decided_by"]) for p in results["pairs"])
    for (decision, by), n in sorted(count.items()):
        print(f"{n:5} {decision} ({by})")
    print("wrote " + ", ".join(str(out / f"results.{x}") for x in ("md", "csv", "json")))


def merge(args):
    out = Path(args.out).resolve()
    if not (out / "pairs.json").exists():
        fail(f"{out} holds no pairs.json. Start with run")
    verdicts, problems = read_verdicts(json.loads((out / "pairs.json").read_text())["pairs"], out)
    if problems:
        print("WARNING: these suspects stay open:\n  " + "\n  ".join(problems))
    write_results(out, verdicts)


def main():
    words = sys.argv[1:]
    at = words.index("--") if "--" in words else len(words)
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    p = commands.add_parser("run", help="extract, match, and write the results and the suspects")
    p.add_argument("--top", required=True, help="the top netlist")
    p.add_argument("--examples", required=True, nargs="+", help="files or folders with the example cells")
    p.add_argument("--out", required=True, help="folder for the results")
    p.add_argument("--batch-size", type=int, default=10, help="suspects per file (default 10)")
    p.add_argument("--force", action="store_true", help="replace the results in the folder")
    m = commands.add_parser("merge", help="write the results again, with the verdicts on the suspects")
    m.add_argument("--out", required=True)
    args = parser.parse_args(words[:at])
    if args.command == "run":
        if args.batch_size < 1:
            fail("--batch-size must be at least 1", 2)
        run(args, words[at + 1:])
    else:
        merge(args)


if __name__ == "__main__":
    main()
