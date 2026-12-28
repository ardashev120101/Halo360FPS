/*
MENU_TYPE_ROWS.H

Halo 360 FPS: words and texts for the rows of the Xbox's EDIT GAMETYPES where the
Xbox has none: in SWAT, Infection and Gun Game (menu_type_rows.c). The functions
take the row's spinner, the last one the number that the one before it gives.
Where the Xbox's own are right, they answer FALSE, 0, NONE or NULL.
*/
#ifndef HALO_MENU_TYPE_ROWS_H
#define HALO_MENU_TYPE_ROWS_H

struct widget_instance;

/* whether the gametype decides the row: then it has no arrows and cannot be
turned */
boolean menu_type_row_fixed(struct widget_instance const *spinner);
/* how many entries the row has beyond the Xbox's */
short menu_type_row_extra_count(struct widget_instance const *spinner);
/* the word that stands in the row */
wchar_t const *menu_type_row_word(struct widget_instance const *spinner);
/* the text under the page while the row has the focus, as a number that a text
box can hold; and the text of such a number */
short menu_type_row_text_index(struct widget_instance const *spinner);
wchar_t const *menu_type_row_text(short text_index);

#endif
