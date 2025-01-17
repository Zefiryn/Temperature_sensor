#include "DEV_Config.h"
#include "fonts.h"

extern uint SCREEN_WIDTH;
extern uint SCREEN_HEIGHT;
extern sFONT* DATA_FONT;
extern sFONT* LARGE_FONT;
extern sFONT* SMALL_FONT;
extern UWORD Imagesize;
extern uint16_t MAX_PARTIAL_REFRESH;

UBYTE* init_display();
char* prepare_info_text(int32_t amount, int type);
void display_center(sFONT* Font, char * pString, UBYTE *Frame);
void display(UBYTE *Frame);
void display_part(UBYTE *Frame);
void display_values(sFONT* Font, UBYTE *Frame, struct reading reading);
void display_voltage(uint16_t voltageValue);
void set_background(UBYTE *Frame, const unsigned char* background);
void wake_up_screen();
void sleep_screen();
const unsigned char* get_background();