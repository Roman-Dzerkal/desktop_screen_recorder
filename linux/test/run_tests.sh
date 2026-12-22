#!/bin/sh
# Runs the native Linux tests with a virtual X11 screen (needs Xvfb).
# Usage: linux/test/run_tests.sh <test executable> [gtest arguments]
#
# -noreset keeps the monitors that the tests add. DISPLAY is replaced by
# xvfb-run, so nothing is drawn on the real screen.
exec env -u WAYLAND_DISPLAY DSR_TEST_XVFB=1 \
  xvfb-run --auto-servernum --server-args='-screen 0 1920x1080x24 -noreset' "$@"
