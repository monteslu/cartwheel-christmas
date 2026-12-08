/* a control fixture: each marked line must be reported */
static const char *const BINDS[] = { "pad:east, key:escape" }; /* FLAG */
static const char *hint(void) { return "Space to jump, Esc to go back"; } /* FLAG */
static const char *hint2(void) { return "{key:space} jump"; } /* FLAG */
static const char *fine(void) { return "{jump} hop a gap"; }
static int jumped(void) { return cw_input_raw()->keys_pressed[CW_KEY_SPACE]; } /* FLAG */
static void on_event(const cw_event *e) { if (e->type == CW_EVENT_KEY) quit(); } /* FLAG */
