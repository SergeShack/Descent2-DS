/* The on-screen keyboard for the engine's text fields (text_input.cpp). */
#pragma once

/* The field and where it is on the top screen, in pixels. */
void d2ds_text_field_drawn(const void *field, int x, int y, int w, int h);
void d2ds_text_field_tapped();
/* Once per top frame, on the SDL thread. */
void d2ds_text_input_after_swap();
