#include "DEV_Config.h"
#include "fonts.h"

extern const int MAIN;
extern const int SETTINGS;
extern const int SETTINGS_TIME;
extern const int SETTINGS_POWER;
extern const int SETTINGS_DISPLAY;
extern const int SETTINGS_HISTORY;
extern const int HISTORY;
extern bool screen_sleeping;
extern uint wait_time_options[13];
extern char* temp_options[2];
struct options {
    uint wait_time;
    uint temp_unit;
    uint date;
    uint month;
    uint year;
    uint hour;
    uint minute;
};

#define MAIN_SCREEN_CONST 0
#define OPTIONS_SCREEN_CONST 1
extern uint MAIN_SCREEN;
extern uint OPTIONS_SCREEN;
extern uint OPTION_SLEEP;
extern uint OPTION_TEMP;
extern uint OPTION_DATE_YEAR;
extern uint OPTION_DATE_MONTH;
extern uint OPTION_DATE_DAY;
extern uint OPTION_TIME_HOUR;
extern uint OPTION_TIME_MINUTE;

extern uint SCREEN_WIDTH;
extern uint SCREEN_HEIGHT;
extern sFONT* DATA_FONT;
extern sFONT* DATA_UNIT_FONT;
extern sFONT* LARGE_DATA_FONT;
extern sFONT* OPTION_FONT;
extern sFONT* OPTION_HEADER_FONT;
extern sFONT* LARGE_FONT;
extern sFONT* SMALL_FONT;
extern UWORD Imagesize;
extern uint16_t MAX_PARTIAL_REFRESH;

UBYTE* init_display();
char* prepare_info_text(int32_t amount, int type);
void display_center(sFONT* font, char * pString, UBYTE *Frame);
void display(UBYTE *frame);
void display_part(UBYTE *frame);
void display_values(sFONT* font, sFONT* unit_font, sFONT* large_font, UBYTE *frame, struct reading* reading, char* temp_unit);
void display_voltage(uint16_t voltageValue);
void display_error();
void display_options(sFONT* header_font, sFONT* option_font, UBYTE *frame, struct options* settings, uint selected_option, bool full_refresh);
void set_background(UBYTE *frame, const unsigned char* background);
void wake_up_screen();
void sleep_screen();
const unsigned char* get_background();
int32_t convert_temp(int32_t temp);