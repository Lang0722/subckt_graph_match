"""What happens to the results of the matching. Nothing yet: this is the place for it.

`pipeline.py` calls postprocess() each time before it writes results.json, results.csv and results.md: after the matching,
and again after a review of the suspects.
"""


def postprocess(results):
    """Takes and returns the content of results.json. Its key "pairs" holds one entry per cell and example:

    {"cell", "example", "decision": "accepted" | "suspect" | "inside" | "ruled_out",
     "decided_by": "matcher" | "inherited" | "twin" | "review", "relation", "reason", "score", ...}
    """
    return results
