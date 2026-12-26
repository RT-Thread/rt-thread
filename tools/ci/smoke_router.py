#!/usr/bin/env python3
#
# Copyright (c) 2026, RT-Thread Development Team
#
# SPDX-License-Identifier: Apache-2.0
#

"""Route RT-Thread QEMU utest jobs by changed files and test tier."""

import argparse
import fnmatch
import json
import os
import sys


def normalize_path(path):
    norm = path.replace("\\", "/").strip()
    while norm.startswith("./"):
        norm = norm[2:]
    return norm


def is_under(path, prefix):
    path = normalize_path(path)
    prefix = normalize_path(prefix).rstrip("/")
    return path == prefix or path.startswith(prefix + "/")


def matches_pattern(path, pattern):
    path = normalize_path(path)
    pattern = normalize_path(pattern).rstrip("/")
    if any(ch in pattern for ch in "*?["):
        return fnmatch.fnmatch(path, pattern) or fnmatch.fnmatch(path, pattern + "/*")
    return is_under(path, pattern)


def is_ignored_path(path, config):
    norm = normalize_path(path)
    low = norm.lower()
    if any(low.startswith(prefix.lower()) for prefix in config.get("ignore_prefixes", [])):
        return True
    if any(low.endswith(suffix.lower()) for suffix in config.get("ignore_suffixes", [])):
        return True
    name = norm.rsplit("/", 1)[-1].lower()
    if name.startswith("readme"):
        return True
    if any(norm.startswith(prefix) for prefix in config.get("full_smoke_exclude_prefixes", [])):
        return True
    return False


def is_full_smoke_trigger(path, config):
    norm = normalize_path(path)
    if norm in config.get("full_smoke_files", []):
        return True
    if any(norm.startswith(prefix) for prefix in config.get("full_smoke_exclude_prefixes", [])):
        return False
    return any(norm.startswith(prefix) for prefix in config.get("full_smoke_prefixes", []))


def read_changed_files(path):
    with open(path, "r", encoding="utf-8") as handle:
        return [normalize_path(line) for line in handle if line.strip()]


def parse_labels(labels_json, labels_csv):
    labels = set()
    if labels_json:
        parsed = json.loads(labels_json)
        if parsed is None:
            parsed = []
        for item in parsed:
            if isinstance(item, str) and item.strip():
                labels.add(item.strip())
            elif isinstance(item, dict) and item.get("name"):
                labels.add(str(item["name"]).strip())
    if labels_csv:
        for item in labels_csv.split(","):
            if item.strip():
                labels.add(item.strip())
    return labels


def _entry_key(item):
    return (item["platform"], item["config_file"])


def _add_l1(selected, config, reason):
    l1_cfg = config.get("l1_config", "default.cfg")
    for pid in config.get("l1_platforms", []):
        selected.setdefault((pid, l1_cfg), set()).add(reason)


def _match_utest_config(path, config):
    prefix = ".github/utest/configs/"
    if not path.startswith(prefix):
        return []
    rel = path[len(prefix) :]
    platforms = config["platforms"]
    full_matrix = config["full_matrix"]
    if rel == "rtsmart/rtsmart.cfg":
        return [
            _entry_key(item)
            for item in full_matrix
            if platforms[item["platform"]]["KERNEL"] == "rtsmart"
        ]
    if rel == "smp/smp.cfg":
        return [
            _entry_key(item)
            for item in full_matrix
            if platforms[item["platform"]]["SMP_RUN"] == "smp"
        ]
    return [_entry_key(item) for item in full_matrix if item["config_file"] == rel]


def _sim_bsp_matches(path, config):
    platforms = config["platforms"]
    matched = []
    for item in config["full_matrix"]:
        bsp = platforms[item["platform"]]["RTT_BSP"]
        if is_under(path, bsp):
            matched.append(_entry_key(item))
    return matched


def _build_matrix(selected_reasons, config):
    platforms = config["platforms"]
    include = []
    details = []
    for item in config["full_matrix"]:
        key = _entry_key(item)
        if key not in selected_reasons:
            continue
        pid, cfg = key
        entry = {
            "platform": platforms[pid],
            "config_file": cfg,
        }
        if "utest_loop" in item:
            entry["utest_loop"] = item["utest_loop"]
        include.append(entry)
        details.append(
            {
                "platform": pid,
                "utest": platforms[pid]["UTEST"],
                "config_file": cfg,
                "reasons": sorted(selected_reasons[key]),
            }
        )
    return {"include": include}, details


def route_changes(
    config,
    changed_files,
    tier="auto",
    event_name="",
    labels=None,
    force_full=False,
):
    labels = labels or set()
    tier = (tier or "auto").strip().lower()
    if tier not in ("auto", "l1", "l2", "full"):
        raise ValueError("Unsupported tier: {}".format(tier))

    full_labels = set(config.get("full_smoke_labels", []))
    matched_full_labels = sorted(labels & full_labels)
    ignored = []
    active = []
    for path in changed_files:
        norm = normalize_path(path)
        if not norm:
            continue
        if is_ignored_path(norm, config):
            ignored.append(norm)
        else:
            active.append(norm)

    selected = {}
    matched_rules = set()
    skipped_notes = []

    if force_full or tier == "full" or event_name == "schedule" or matched_full_labels:
        if force_full:
            reason = "full-fallback"
        elif tier == "full":
            reason = "tier:full"
        elif event_name == "schedule":
            reason = "event:schedule"
        else:
            reason = "label:{}".format(",".join(matched_full_labels))
        matched_rules.add(reason)
        for item in config["full_matrix"]:
            selected.setdefault(_entry_key(item), set()).add(reason)
        matrix, details = _build_matrix(selected, config)
        return {
            "tier_resolved": "full",
            "reason": reason,
            "active_files": active,
            "ignored_files": ignored,
            "matched_rules": sorted(matched_rules),
            "skipped_notes": skipped_notes,
            "matrix": matrix,
            "details": details,
            "total_full_jobs": len(config["full_matrix"]),
        }

    if tier == "l1":
        matched_rules.add("tier:l1")
        _add_l1(selected, config, "tier:l1")
        matrix, details = _build_matrix(selected, config)
        return {
            "tier_resolved": "l1",
            "reason": "tier:l1",
            "active_files": active,
            "ignored_files": ignored,
            "matched_rules": sorted(matched_rules),
            "skipped_notes": skipped_notes,
            "matrix": matrix,
            "details": details,
            "total_full_jobs": len(config["full_matrix"]),
        }

    if not active:
        skipped_notes.append("No non-documentation, non-excluded source files changed.")
        matrix, details = _build_matrix(selected, config)
        return {
            "tier_resolved": "none",
            "reason": "no-relevant-changes",
            "active_files": active,
            "ignored_files": ignored,
            "matched_rules": [],
            "skipped_notes": skipped_notes,
            "matrix": matrix,
            "details": details,
            "total_full_jobs": len(config["full_matrix"]),
        }

    full_triggers = [path for path in active if is_full_smoke_trigger(path, config)]
    if full_triggers:
        reason = "global:{}".format(full_triggers[0])
        matched_rules.add(reason)
        for item in config["full_matrix"]:
            selected.setdefault(_entry_key(item), set()).add(reason)
        matrix, details = _build_matrix(selected, config)
        return {
            "tier_resolved": "full",
            "reason": reason,
            "active_files": active,
            "ignored_files": ignored,
            "matched_rules": sorted(matched_rules),
            "skipped_notes": skipped_notes,
            "matrix": matrix,
            "details": details,
            "total_full_jobs": len(config["full_matrix"]),
        }

    non_sim_bsps = []
    routes = config.get("routes", [])
    for path in active:
        matched_any = False

        if path.startswith(".github/utest/configs/"):
            cfg_keys = _match_utest_config(path, config)
            if cfg_keys:
                matched_any = True
                rule_name = "utest-cfg:{}".format(path[len(".github/utest/configs/") :])
                matched_rules.add(rule_name)
                for key in cfg_keys:
                    selected.setdefault(key, set()).add(rule_name)
            continue

        if path.startswith("bsp/"):
            sim_keys = _sim_bsp_matches(path, config)
            if sim_keys:
                matched_any = True
                rule_name = "sim-bsp"
                matched_rules.add(rule_name)
                for key in sim_keys:
                    selected.setdefault(key, set()).add(rule_name)
            else:
                non_sim_bsps.append(path)
            continue

        for rule in routes:
            if any(matches_pattern(path, pat) for pat in rule.get("patterns", [])):
                matched_any = True
                rule_name = "route:{}".format(rule["name"])
                matched_rules.add(rule_name)
                if rule.get("include_l1"):
                    _add_l1(selected, config, rule_name)
                for target in rule.get("select", []):
                    selected.setdefault(_entry_key(target), set()).add(rule_name)

        if not matched_any:
            rule_name = "unmatched-fallback-l1"
            matched_rules.add(rule_name)
            _add_l1(selected, config, rule_name)

    if non_sim_bsps:
        skipped_notes.append(
            "Skipped simulation for non-QEMU BSP path(s): {} (covered by BSP build check).".format(
                ", ".join(sorted(set(non_sim_bsps))[:10])
            )
        )

    matrix, details = _build_matrix(selected, config)
    if not details:
        tier_resolved = "none"
        reason = "non-sim-bsp-only"
    else:
        l1_keys = {(pid, config.get("l1_config", "default.cfg")) for pid in config.get("l1_platforms", [])}
        selected_keys = set(selected.keys())
        tier_resolved = "l1" if selected_keys <= l1_keys else "l2"
        reason = "targeted-routes"

    return {
        "tier_resolved": tier_resolved,
        "reason": reason,
        "active_files": active,
        "ignored_files": ignored,
        "matched_rules": sorted(matched_rules),
        "skipped_notes": skipped_notes,
        "matrix": matrix,
        "details": details,
        "total_full_jobs": len(config["full_matrix"]),
    }


def render_summary(result):
    lines = [
        "### QEMU Smoke Router Summary",
        "",
        "- **Resolved tier**: `{}` (`{}`)".format(result["tier_resolved"], result["reason"]),
        "- **Selected jobs**: `{}` / `{}`".format(len(result["details"]), result["total_full_jobs"]),
        "- **Active changed files**: `{}` (ignored: `{}`)".format(
            len(result["active_files"]), len(result["ignored_files"])
        ),
    ]
    if result["matched_rules"]:
        lines.append("- **Matched rules**: {}".format(", ".join("`{}`".format(r) for r in result["matched_rules"])))
    for note in result["skipped_notes"]:
        lines.append("- **Note**: {}".format(note))
    if result["details"]:
        lines.extend(["", "| Platform | Config | Reasons |", "|---|---|---|"])
        for row in result["details"]:
            lines.append(
                "| `{}` (`{}`) | `{}` | {} |".format(
                    row["utest"], row["platform"], row["config_file"], ", ".join(row["reasons"])
                )
            )
    return "\n".join(lines) + "\n"


def write_github_output(result, output_path):
    if not output_path:
        return
    job_count = len(result["details"])
    with open(output_path, "a", encoding="utf-8") as handle:
        handle.write("has_jobs={}\n".format("true" if job_count > 0 else "false"))
        handle.write("tier_resolved={}\n".format(result["tier_resolved"]))
        handle.write("job_count={}\n".format(job_count))
        handle.write("matrix={}\n".format(json.dumps(result["matrix"], separators=(",", ":"))))


def main():
    parser = argparse.ArgumentParser(description="Select tiered QEMU utest matrix from changed files.")
    parser.add_argument("--routes", required=True, help="Path to .github/smoke-routes.json")
    parser.add_argument("--tier", default="auto", help="auto, l1, l2, or full")
    parser.add_argument("--event-name", default="", help="GitHub event name")
    parser.add_argument("--labels", default="", help="Comma-separated PR labels")
    parser.add_argument("--labels-json", default="", help="JSON array of PR labels or label objects")
    parser.add_argument("--changed-files", default="", help="Newline-delimited list of changed files")
    parser.add_argument("--force-full", action="store_true", help="Force the full matrix")
    parser.add_argument("--output", default=os.getenv("GITHUB_OUTPUT", ""), help="GitHub output file")
    parser.add_argument("--summary", default=os.getenv("GITHUB_STEP_SUMMARY", ""), help="GitHub step summary file")
    args = parser.parse_args()

    with open(args.routes, "r", encoding="utf-8") as handle:
        config = json.load(handle)

    changed_files = read_changed_files(args.changed_files) if args.changed_files else []
    labels = parse_labels(args.labels_json, args.labels)
    result = route_changes(
        config=config,
        changed_files=changed_files,
        tier=args.tier,
        event_name=args.event_name,
        labels=labels,
        force_full=args.force_full,
    )

    summary = render_summary(result)
    print(summary)
    if args.summary:
        with open(args.summary, "a", encoding="utf-8") as handle:
            handle.write(summary + "\n")
    write_github_output(result, args.output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
