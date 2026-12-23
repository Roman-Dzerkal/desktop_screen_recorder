#!/bin/sh
# Runs the native Linux tests with a virtual X11 screen (needs Xvfb) and, if
# pulseaudio is installed, a virtual sound card.
# Usage: linux/test/run_tests.sh <test executable> [gtest arguments]
#
# -noreset keeps the monitors that the tests add. DISPLAY is replaced by
# xvfb-run, so nothing is drawn on the real screen. GTK finds a Wayland session
# also without WAYLAND_DISPLAY, so it is told to use X11.
#
# DSR_TEST_WM=openbox also starts that window manager. The integration tests of
# the example need one to list windows; the native tests start their own.
#
# DSR_TEST_PULSEAUDIO: another pulseaudio executable. The server is private to
# the tests: nothing is played or recorded on the real devices.
pulseaudio=${DSR_TEST_PULSEAUDIO:-pulseaudio}
if command -v "$pulseaudio" >/dev/null; then
  directory=$(mktemp -d)
  # "speakers" is the output device; what is played on "voice" comes out of the
  # microphone.
  # Without D-Bus, where only one server can have its name.
  env PULSE_RUNTIME_PATH="$directory" PULSE_STATE_PATH="$directory" \
    DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent \
    "$pulseaudio" -n --daemonize=no --use-pid-file=no --exit-idle-time=-1 \
    --high-priority=no --realtime=no --log-level=error --log-target=null \
    -L "module-native-protocol-unix socket=$directory/native auth-anonymous=1" \
    -L "module-null-sink sink_name=speakers rate=48000 norewinds=1" \
    -L "module-null-sink sink_name=voice rate=48000 norewinds=1" \
    -L "module-remap-source source_name=microphone master=voice.monitor source_properties=device.description=Microphone" &
  server=$!
  trap 'kill "$server"; wait "$server"; rm -rf "$directory"' EXIT
  export PULSE_SERVER="unix:$directory/native" DSR_TEST_PULSE=1
  tries=0
  while [ ! -S "$directory/native" ] && [ "$tries" -lt 50 ]; do
    sleep 0.1
    tries=$((tries + 1))
  done
fi
if [ -n "$DSR_TEST_WM" ]; then
  # xvfb-run ends the screen, and with it the window manager.
  set -- sh -c '"$DSR_TEST_WM" & "$@"' sh "$@"
fi
env -u WAYLAND_DISPLAY DSR_TEST_XVFB=1 GDK_BACKEND=x11 \
  xvfb-run --auto-servernum --server-args='-screen 0 1920x1080x24 -noreset' "$@"
