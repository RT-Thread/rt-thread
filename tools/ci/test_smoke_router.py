#!/usr/bin/env python3
#
# Copyright (c) 2026, RT-Thread Development Team
#
# SPDX-License-Identifier: Apache-2.0
#

import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import smoke_router


REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ROUTES_PATH = os.path.join(REPO_ROOT, ".github", "smoke-routes.json")
UTEST_CFG_ROOT = os.path.join(REPO_ROOT, ".github", "utest", "configs")


class SmokeRouterConfigTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(ROUTES_PATH, "r", encoding="utf-8") as handle:
            cls.config = json.load(handle)

    def test_schema_and_matrix_integrity(self):
        platforms = self.config["platforms"]
        full_matrix = self.config["full_matrix"]
        full_keys = set()

        for pid in self.config["l1_platforms"]:
            self.assertIn(pid, platforms)

        for item in full_matrix:
            pid = item["platform"]
            cfg = item["config_file"]
            self.assertIn(pid, platforms)
            cfg_path = os.path.join(UTEST_CFG_ROOT, cfg)
            self.assertTrue(os.path.isfile(cfg_path), "Missing config: {}".format(cfg_path))
            key = (pid, cfg)
            self.assertNotIn(key, full_keys, "Duplicate matrix entry: {}".format(key))
            full_keys.add(key)

        for rule in self.config["routes"]:
            for target in rule.get("select", []):
                key = (target["platform"], target["config_file"])
                self.assertIn(key, full_keys, "Route {} references unknown entry {}".format(rule["name"], key))

    def _keys(self, result):
        return {(row["platform"], row["config_file"]) for row in result["details"]}

    def test_docs_and_test_only_skip(self):
        res = smoke_router.route_changes(
            self.config,
            [
                "README.md",
                "documentation/foo/bar.md",
                "tools/ci/test_smoke_router.py",
                "tools/ci/test_run_dlmodule_qemu.py",
            ],
            tier="auto",
        )
        self.assertEqual(res["tier_resolved"], "none")
        self.assertEqual(res["details"], [])

    def test_non_sim_bsp_skips_simulation(self):
        res = smoke_router.route_changes(
            self.config,
            ["bsp/stm32/stm32f407-rt-spark/board/board.c"],
            tier="auto",
        )
        self.assertEqual(res["tier_resolved"], "none")
        self.assertEqual(res["details"], [])
        self.assertTrue(any("non-QEMU BSP" in note for note in res["skipped_notes"]))

    def test_sim_bsp_runs_only_that_bsp(self):
        res = smoke_router.route_changes(
            self.config,
            ["bsp/qemu-mps2-an386/drivers/drv_uart.c"],
            tier="auto",
        )
        self.assertEqual(res["tier_resolved"], "l2")
        self.assertEqual(
            self._keys(res),
            {
                ("cm4f", "default.cfg"),
                ("cm4f", "kernel/kernel_basic.cfg"),
                ("cm4f", "kernel/ipc.cfg"),
                ("cm4f", "kernel/mem.cfg"),
            },
        )

    def test_cortex_m_route_targets_cm4f_and_l1(self):
        res = smoke_router.route_changes(
            self.config,
            ["libcpu/arm/cortex-m4/cpuport.c"],
            tier="auto",
        )
        self.assertEqual(res["tier_resolved"], "l2")
        self.assertEqual(
            self._keys(res),
            {
                ("a9", "default.cfg"),
                ("cm4f", "default.cfg"),
                ("cm4f", "kernel/kernel_basic.cfg"),
                ("cm4f", "kernel/ipc.cfg"),
                ("cm4f", "kernel/mem.cfg"),
                ("riscv", "default.cfg"),
                ("aarch64-virt", "default.cfg"),
            },
        )

    def test_scheduler_clock_upgrades_across_up_smp_rtsmart(self):
        res = smoke_router.route_changes(self.config, ["src/clock.c"], tier="auto")
        self.assertEqual(res["tier_resolved"], "l2")
        keys = self._keys(res)
        self.assertIn(("cm4f", "kernel/kernel_basic.cfg"), keys)
        self.assertIn(("a9-smp", "kernel/ipc.cfg"), keys)
        self.assertIn(("riscv-rtsmart", "kernel/mem.cfg"), keys)
        self.assertIn(("rh850", "kernel/kernel_basic.cfg"), keys)
        self.assertLess(len(keys), len(self.config["full_matrix"]))

    def test_driver_subsystem_route_is_targeted(self):
        res = smoke_router.route_changes(self.config, ["components/drivers/spi/spi_core.c"], tier="auto")
        keys = self._keys(res)
        self.assertIn(("a9", "components/spi.cfg"), keys)
        self.assertIn(("cm4f", "default.cfg"), keys)
        self.assertNotIn(("a9", "components/lwip.cfg"), keys)
        self.assertEqual(len(keys), 5)

    def test_net_and_lwp_routes(self):
        net_res = smoke_router.route_changes(self.config, ["components/net/lwip/src/core/tcp.c"], tier="auto")
        net_keys = self._keys(net_res)
        self.assertIn(("a9", "components/lwip.cfg"), net_keys)
        self.assertIn(("a9", "components/netdev.cfg"), net_keys)
        self.assertIn(("a9", "components/sal.cfg"), net_keys)

        lwp_res = smoke_router.route_changes(self.config, ["components/lwp/lwp.c"], tier="auto")
        lwp_keys = self._keys(lwp_res)
        self.assertIn(("a9-rtsmart", "kernel/kernel_basic.cfg"), lwp_keys)
        self.assertIn(("riscv-rtsmart", "kernel/ipc.cfg"), lwp_keys)
        self.assertIn(("xuantie-rtsmart", "kernel/mem.cfg"), lwp_keys)

    def test_ulog_route_and_utest_loop_preserved(self):
        res = smoke_router.route_changes(self.config, ["components/utilities/ulog/ulog.c"], tier="auto")
        keys = self._keys(res)
        self.assertIn(("a9", "components/ulog-default.cfg"), keys)
        self.assertIn(("a9", "components/ulog-async.cfg"), keys)
        self.assertEqual(len(keys), 10)
        loops = {
            entry["config_file"]: entry.get("utest_loop")
            for entry in res["matrix"]["include"]
            if entry["config_file"].startswith("components/ulog-")
        }
        self.assertEqual(loops["components/ulog-default.cfg"], 5)
        self.assertEqual(loops["components/ulog-lean.cfg"], 1)

    def test_path_normalization_and_boundary_edges(self):
        self.assertEqual(
            smoke_router.normalize_path("./.github/utest/configs/components/dac.cfg"),
            ".github/utest/configs/components/dac.cfg",
        )
        self.assertEqual(
            smoke_router.normalize_path("bsp\\qemu-mps2-an386\\drivers\\drv_uart.c"),
            "bsp/qemu-mps2-an386/drivers/drv_uart.c",
        )
        self.assertTrue(smoke_router.is_under("components/drivers/spi/spi.c", "components/drivers/spi"))
        self.assertFalse(smoke_router.is_under("components/drivers/spi_extra/foo.c", "components/drivers/spi"))
        self.assertTrue(smoke_router.matches_pattern("libcpu/arm/cortex-m4/cpuport.c", "libcpu/arm/cortex-m*"))
        self.assertFalse(smoke_router.matches_pattern("components/drivers/spi_extra/foo.c", "components/drivers/spi"))
        self.assertTrue(smoke_router.is_ignored_path("./documentation/guide.md", self.config))
        self.assertFalse(smoke_router.is_ignored_path("./.github/utest/configs/components/dac.cfg", self.config))

    def test_utest_config_file_routes_precisely(self):
        dac_res = smoke_router.route_changes(self.config, [".github/utest/configs/components/dac.cfg"], tier="auto")
        self.assertEqual(self._keys(dac_res), {("a9", "components/dac.cfg")})

        smp_res = smoke_router.route_changes(self.config, [".github/utest/configs/smp/smp.cfg"], tier="auto")
        self.assertTrue(len(smp_res["details"]) > 0)
        for row in smp_res["details"]:
            self.assertEqual(self.config["platforms"][row["platform"]]["SMP_RUN"], "smp")

    def test_full_smoke_triggers(self):
        for kwargs in [
            {"changed_files": ["Kconfig"], "tier": "auto"},
            {"changed_files": ["include/rtthread.h"], "tier": "auto"},
            {"changed_files": [".github/workflows/utest_auto_run.yml"], "tier": "auto"},
            {"changed_files": [".github/smoke-routes.json"], "tier": "auto"},
            {"changed_files": ["components/drivers/spi/spi_core.c"], "tier": "auto", "labels": {"ci:full-smoke"}},
            {"changed_files": [], "tier": "full"},
            {"changed_files": [], "tier": "auto", "event_name": "schedule"},
            {"changed_files": ["bsp/stm32/stm32f407-rt-spark/board/board.c"], "tier": "auto", "force_full": True},
        ]:
            res = smoke_router.route_changes(self.config, **kwargs)
            self.assertEqual(res["tier_resolved"], "full", kwargs)
            self.assertEqual(len(res["details"]), len(self.config["full_matrix"]), kwargs)

    def test_l1_tier_and_unmatched_fallback(self):
        expected_l1 = {(pid, "default.cfg") for pid in self.config["l1_platforms"]}
        l1_res = smoke_router.route_changes(self.config, [], tier="l1")
        self.assertEqual(l1_res["tier_resolved"], "l1")
        self.assertEqual(self._keys(l1_res), expected_l1)

        fb_res = smoke_router.route_changes(self.config, ["components/drivers/new_subsys/foo.c"], tier="auto")
        self.assertEqual(fb_res["tier_resolved"], "l1")
        self.assertEqual(self._keys(fb_res), expected_l1)

    def test_parse_labels_handles_null_and_non_pr_events(self):
        self.assertEqual(smoke_router.parse_labels("null", ""), set())
        self.assertEqual(smoke_router.parse_labels("", ""), set())
        self.assertEqual(smoke_router.parse_labels('[{"name": "ci:full-smoke"}]', ""), {"ci:full-smoke"})

        for event_name in ("push", "workflow_dispatch"):
            labels = smoke_router.parse_labels("null", "")
            res = smoke_router.route_changes(
                self.config,
                [],
                tier="full",
                event_name=event_name,
                labels=labels,
            )
            self.assertEqual(res["tier_resolved"], "full", event_name)
            self.assertEqual(len(res["details"]), len(self.config["full_matrix"]), event_name)

    def test_github_output_and_summary(self):
        res = smoke_router.route_changes(self.config, ["components/drivers/i2c/i2c_core.c"], tier="auto")
        with tempfile.TemporaryDirectory() as tmp:
            out_path = os.path.join(tmp, "out")
            smoke_router.write_github_output(res, out_path)
            with open(out_path, "r", encoding="utf-8") as handle:
                content = handle.read()
            self.assertIn("has_jobs=true\n", content)
            self.assertIn("tier_resolved=l2\n", content)
            self.assertIn("job_count=5\n", content)
        summary = smoke_router.render_summary(res)
        self.assertIn("QEMU Smoke Router Summary", summary)
        self.assertIn("components/i2c.cfg", summary)


if __name__ == "__main__":
    unittest.main()
