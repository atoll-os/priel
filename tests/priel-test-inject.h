/*
 * SPDX-FileCopyrightText: 2026 Pascal Garber
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <gio/gio.h>

/* The injector runs with --hold: it prints a line when the trace is played and keeps its virtual
 * touchscreen until its stdin closes. Without that, the device is removed the moment the process
 * exits, while the test, slow to render a fullscreen window, may still hold touch events queued
 * for it; GDK then dispatches an event whose device has no seat and gtk_main_do_event dereferences
 * it (SIGSEGV: about one run in fifteen in tracker display, once in 1350 display runs in refresh
 * view display). Draining before the device goes ends it, for every test that replays a trace. */

static void
priel_test_inject_spin (guint ms)
{
  gint64 end = g_get_monotonic_time () + (gint64) ms * 1000;

  while (g_get_monotonic_time () < end)
    g_main_context_iteration (NULL, FALSE), g_usleep (1000);
}

static void
priel_test_inject_flag (GObject      *source,
                        GAsyncResult *result,
                        gpointer      flag)
{
  if (G_IS_DATA_INPUT_STREAM (source))
    g_free (g_data_input_stream_read_line_finish (G_DATA_INPUT_STREAM (source), result, NULL, NULL));
  *(gboolean *) flag = TRUE;
}

/* Replays the trace at PATH, lets the client drain for SETTLE_MS while the touchscreen still
 * exists, then releases the device and waits for the injector to exit. */
static inline void
priel_test_inject_trace (const char *path,
                         guint       settle_ms)
{
  GError           *error = NULL;
  GSubprocess      *proc = g_subprocess_new (G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE,
                                             &error, "python3", INJECT_PROGRAM, "--hold", path, NULL);
  GDataInputStream *lines;
  gboolean          played = FALSE;
  gboolean          done = FALSE;

  g_assert_no_error (error);
  lines = g_data_input_stream_new (g_subprocess_get_stdout_pipe (proc));
  g_data_input_stream_read_line_async (lines, G_PRIORITY_DEFAULT, NULL, priel_test_inject_flag, &played);
  while (!played)
    g_main_context_iteration (NULL, TRUE);
  priel_test_inject_spin (settle_ms);
  g_assert_true (g_output_stream_close (g_subprocess_get_stdin_pipe (proc), NULL, NULL));
  g_subprocess_wait_async (proc, NULL, priel_test_inject_flag, &done);
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  g_assert_true (g_subprocess_get_successful (proc));
  priel_test_inject_spin (200);
  g_object_unref (lines);
  g_object_unref (proc);
}

/* A keyboard on the seat for as long as the test runs, for a test that opens popups without one of the
 * injector's commands. The injector ends when the test does and its stdin closes. */
static inline void
priel_test_hold_keyboard (void)
{
  g_autoptr (GError) error = NULL;
  /* Not unreffed: that would close the pipe. */
  GSubprocess *proc = g_subprocess_new (G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE,
                                        &error, "python3", INJECT_PROGRAM, "--keyboard", NULL);
  g_autoptr (GDataInputStream) lines = NULL;
  gboolean played = FALSE;

  g_assert_no_error (error);
  lines = g_data_input_stream_new (g_subprocess_get_stdout_pipe (proc));
  g_data_input_stream_read_line_async (lines, G_PRIORITY_DEFAULT, NULL, priel_test_inject_flag, &played);
  while (!played)
    g_main_context_iteration (NULL, TRUE);
}
