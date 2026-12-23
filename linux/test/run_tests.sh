#!/bin/sh
# Runs the native Linux tests with a virtual X11 screen (needs Xvfb).
# Usage: linux/test/run_tests.sh <test executable> [gtest arguments]
#
# -noreset keeps the monitors that the tests add. DISPLAY is replaced by
# xvfb-run, so nothing is drawn on the real screen. GTK finds a Wayland session
# also without WAYLAND_DISPLAY, so it is told to use X11.
#
# DSR_TEST_WM=openbox also starts that window manager. The integration tests of
# the example need one to list windows; the native tests start their own.
if [ -n "$DSR_TEST_WM" ]; then
  # xvfb-run ends the screen, and with it the window manager.
  set -- sh -c '"$DSR_TEST_WM" & "$@"' sh "$@"
fi
exec env -u WAYLAND_DISPLAY DSR_TEST_XVFB=1 GDK_BACKEND=x11 \
  xvfb-run --auto-servernum --server-args='-screen 0 1920x1080x24 -noreset' "$@"
