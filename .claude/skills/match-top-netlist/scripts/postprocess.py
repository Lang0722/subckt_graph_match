"""What happens to the results after the review. Nothing yet: this is the place for it.

`pipeline.py merge` calls postprocess() once, before it writes results.json, results.csv and results.md.
"""


def postprocess(results):
    """Takes and returns the content of results.json. Its key "pairs" holds one entry per cell and example:

    {"cell", "example", "decision": "accepted" | "ruled_out" | "unsure" | "unreviewed",
     "decided_by": "matcher" | "review" | "inherited" | "twin", "relation", "reason", "score", ...}
    """
    return results
