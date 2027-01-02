"""Custom wptrunner product for BloodBrowser.

Registered with the ``wptrunner.products`` entry point group.  The product
launches BloodBrowser headless plus a small W3C WebDriver adapter
(tools/wpt/blood_driver.py) that adds the window/element/timeout plumbing the
built-in BloodBrowser server does not implement.
"""
from __future__ import annotations

import os
import sys

from wptrunner.browsers.base import WebDriverBrowser
from wptrunner.executors import executor_kwargs as base_executor_kwargs
from wptrunner.executors.executorwebdriver import WebDriverTestharnessExecutor
from wptrunner.products import Product

HERE = os.path.dirname(os.path.abspath(__file__))
ADAPTER = os.path.join(os.path.dirname(os.path.dirname(HERE)), "blood_driver.py")


def check_args(**kwargs):
    # The adapter starts BloodBrowser itself; --binary is the browser executable.
    return None


def browser_kwargs(logger, test_type, run_info_data, config, subsuite, **kwargs):
    binary = kwargs.get("binary")
    if not binary:
        binary = os.environ.get("BLOODBROWSER_BIN")
    if not binary:
        raise ValueError("BloodBrowser binary not supplied (use --binary or BLOODBROWSER_BIN)")
    port = int(os.environ.get("BLOODBROWSER_WPT_PORT", "9515"))
    return {
        "binary": binary,
        "port": port,
        "webdriver_binary": sys.executable,
        "webdriver_args": [
            ADAPTER,
            "--port", str(port),
            "--blood", binary,
            "--log", os.path.join("wpt_adapter.log"),
        ],
        "host": "127.0.0.1",
        "headless": True,
    }


def executor_kwargs(logger, test_type, test_environment, run_info_data, **kwargs):
    rv = base_executor_kwargs(test_type, test_environment, run_info_data, **kwargs)
    rv["capabilities"] = {}
    return rv


def env_options():
    # Use loopback directly: the built-in browser has no HOST_FILE/web-platform.test
    # support.  Origin-sensitive tests are documented as a known gap.
    return {
        "server_host": "127.0.0.1",
        "browser_host": "127.0.0.1",
        "supports_debugger": False,
    }


def env_extras(**kwargs):
    return []


def get_timeout_multiplier(test_type, run_info_data, **kwargs):
    return 1.0


def get_product():
    return Product(
        name="bloodbrowser",
        browser_classes={None: BloodBrowser},
        check_args=check_args,
        get_browser_kwargs=browser_kwargs,
        get_executor_kwargs=executor_kwargs,
        env_options=env_options(),
        get_env_extras=env_extras,
        get_timeout_multiplier=get_timeout_multiplier,
        executor_classes={
            "testharness": WebDriverTestharnessExecutor,
        },
        run_info_extras=lambda logger, **kwargs: {
            "browser": "bloodbrowser",
            "wpt_adapter": "tools/wpt/blood_driver.py",
        },
    )


class BloodBrowser(WebDriverBrowser):
    init_timeout = 120
    shutdown_retry_attempts = 3

    def is_alive(self):
        return super().is_alive()

    def stop(self, force=False):
        # The adapter owns the child browser; killing it also terminates BloodBrowser.
        return super().stop(force=force)
