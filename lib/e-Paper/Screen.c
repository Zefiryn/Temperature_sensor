#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "DEV_Config.h"
#include "Debug.h"
#include "GUI_Paint.h"
#include "sensor.h"
#include "EPD_2in9_V2.h"
#include "EPD_3in7.h"
#include "fonts.h"
#include "Screen.h"
#include "ImageData.h"
#include "font36.c"
#include "font40.c"
#include "font52.c"
#include "font72.c"

uint SCREEN_WIDTH;
uint SCREEN_HEIGHT;
sFONT* DATA_FONT;
sFONT* DATA_UNIT_FONT;
sFONT* LARGE_DATA_FONT;
sFONT* LARGE_FONT;
sFONT* SMALL_FONT;
sFONT* BATTERY_FONT;
sFONT* OPTION_FONT;
sFONT* OPTION_HEADER_FONT;
uint16_t MAX_PARTIAL_REFRESH;
static UBYTE *frame;
UWORD image_size;

uint16_t TEMP_START;
uint16_t TEMP_WIDTH;
uint16_t HUMIDITY_START;
uint16_t HUMIDITY_WIDTH;
uint16_t PRESSURE_START;
uint16_t PRESSURE_WIDTH;
uint16_t ROTATION;
uint8_t COLOR_SCALE;
uint START_LINE_TEMP;
uint START_LINE_OTHER;

bool screen_sleeping = false;
uint wait_time_options[13] = {10,15,20,30,45,60,90,120,180,240,300,600,900};
char* temp_options[2] = {"C", "F"};

uint MAIN_SCREEN = MAIN_SCREEN_CONST;
uint OPTIONS_SCREEN = OPTIONS_SCREEN_CONST;
uint OPTION_SLEEP = 0;
uint OPTION_TEMP = 1;
uint OPTION_DATE_DAY = 2;
uint OPTION_DATE_MONTH = 3;
uint OPTION_DATE_YEAR = 4;
uint OPTION_TIME_HOUR = 5;
uint OPTION_TIME_MINUTE = 6;

UBYTE* init_display()
{
    if(DEV_Module_Init()!=0){
        #if defined(DEBUG) || defined(DEBUG_EPD)
        printf("Failed to init the display\r\n");
        #endif
        return frame;
    }
    #if defined(DEBUG) || defined(DEBUG_EPD)
    printf("Initialize display %d\r\n", DISPLAY);
    #endif
    #if DISPLAY == D2IN9_V2
        SCREEN_WIDTH = EPD_2IN9_V2_WIDTH;
        SCREEN_HEIGHT = EPD_2IN9_V2_HEIGHT;
        TEMP_START = 15;
        TEMP_WIDTH = 44;
        HUMIDITY_START = 115;
        HUMIDITY_WIDTH = 70;
        PRESSURE_START = 205;
        PRESSURE_WIDTH = 82;
        ROTATION = 270;
        COLOR_SCALE = 2;
        DATA_FONT = &Font16;
        LARGE_FONT = &Font20;
        OPTION_FONT = &Font16;
        SMALL_FONT = &Font12;
        BATTERY_FONT = &Font8;
        START_LINE = 100;
        MAX_PARTIAL_REFRESH = 5;
        image_size = ((SCREEN_WIDTH % 8 == 0)? (SCREEN_WIDTH / 8 ): (SCREEN_WIDTH / 8 + 1)) * SCREEN_HEIGHT;
        EPD_2IN9_V2_Init();
        EPD_2IN9_V2_Clear();
    #elif DISPLAY == D3IN7
        SCREEN_WIDTH = EPD_3IN7_WIDTH;
        SCREEN_HEIGHT = EPD_3IN7_HEIGHT;
        TEMP_START = 120;
        TEMP_WIDTH = EPD_3IN7_HEIGHT - (2 * TEMP_START);
        HUMIDITY_START = 45;
        HUMIDITY_WIDTH = 110;
        PRESSURE_START = 275;
        PRESSURE_WIDTH = 185;
        DATA_FONT = &Font52;
        DATA_UNIT_FONT = &Font40;
        LARGE_DATA_FONT = &Font72;
        LARGE_FONT = &Font40;
        OPTION_FONT = &Font24;
        OPTION_HEADER_FONT = &Font36;
        SMALL_FONT = &Font16;
        BATTERY_FONT = &Font12;
        ROTATION = 270;
        COLOR_SCALE = 4;
        START_LINE_TEMP = 30;
        START_LINE_OTHER = 220;
        MAX_PARTIAL_REFRESH = 5;
        image_size = ((SCREEN_WIDTH % 4 == 0)? (SCREEN_WIDTH / 4 ): (SCREEN_WIDTH / 4 + 1)) * SCREEN_HEIGHT;
        EPD_3IN7_4Gray_Init();
        EPD_3IN7_4Gray_Clear();
        if (COLOR_SCALE == 2) {
            EPD_3IN7_1Gray_Init();
            EPD_3IN7_1Gray_Clear();
        }
    #endif

    if((frame = (UBYTE *)malloc(image_size)) == NULL) {
        #if defined(DEBUG) || defined(DEBUG_EPD)
        printf("Failed to apply for black memory...\r\n");
        #endif
        return frame;
    }
    Paint_NewImage(frame, SCREEN_WIDTH, SCREEN_HEIGHT, ROTATION, WHITE);
    Paint_SelectImage(frame);
    Paint_SetScale(COLOR_SCALE);
    Paint_Clear(WHITE);
    display(frame);
    DEV_Delay_ms(100);
    return frame;
}

void display(UBYTE *frame) {
    if (screen_sleeping) {
        wake_up_screen();
    }
    #if DISPLAY == D2IN9_V2
        EPD_2IN9_V2_Display(frame);
    #elif DISPLAY == D3IN7
        COLOR_SCALE == 2 ? EPD_3IN7_1Gray_Display(frame) : EPD_3IN7_4Gray_Display(frame);
    #endif
    DEV_Delay_ms(100);
}

void display_part(UBYTE *frame) {
    if (screen_sleeping) {
        wake_up_screen();
    }
    #if DISPLAY == D2IN9_V2
        EPD_2IN9_V2_Display_Partial(frame);
    #elif DISPLAY == D3IN7
        COLOR_SCALE == 2 ? EPD_3IN7_1Gray_Display_Part(frame, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT) : EPD_3IN7_4Gray_Display(frame);
    #endif
    DEV_Delay_ms(100);
}


void wake_up_screen() {
    #if DISPLAY == D2IN9_V2
        EPD_2IN9_V2_Init();
        EPD_2IN9_V2_Clear();
    #elif DISPLAY == D3IN7
        COLOR_SCALE == 2 ? EPD_3IN7_1Gray_Init() : EPD_3IN7_4Gray_Init();
        COLOR_SCALE == 2 ? EPD_3IN7_1Gray_Clear() : EPD_3IN7_4Gray_Clear();
    #endif
    DEV_Delay_ms(100);
}

void sleep_screen() {
    #if DISPLAY == D2IN9_V2
        EPD_2IN9_V2_Sleep();
    #elif DISPLAY == D3IN7
        EPD_3IN7_Sleep();
    #endif
    screen_sleeping = true;
    DEV_Delay_ms(100);
}

const unsigned char* get_background() {
    #if DISPLAY == D2IN9_V2
        return background_2in9;
    #elif DISPLAY == D3IN7
        return COLOR_SCALE == 2 ? background_3in7 : background_3in7_gray;
    #endif
}


char* prepare_info_text(int32_t amount, int type) {
    float converted = type == 3 ? amount / 1024.0 : amount / 100.0;
    char *unit = malloc(5);
    char *format = "%.0f";

    if (type == 1) {
        if (converted < 0 && converted > -0.1) {//prevent displaying -0
            converted = 0.;
        }
        double interger_part;
        modf( converted, &interger_part );
        converted = interger_part;
    }
    if (type == 4) {
        converted = (abs(amount) % 100) / 10;
    }
    
    int len = snprintf(NULL, 0, format, converted);
    char *result = malloc(len + 1);
    snprintf(result, len + 1, format, converted);

    return result;
}


void display_center(sFONT* font, char * pString, UBYTE *frame) {
    int font_char_width = font->Width;
    int font_height = font->Height;
    int text_length = strlen(pString);
    uint16_t start_x = (SCREEN_HEIGHT / 2) - ((text_length * font_char_width) / 2);
    uint16_t start_y = (SCREEN_WIDTH / 2) - (font_height / 2);
    #if defined(DEBUG) || defined(DEBUG_EPD)
        printf("textLength %d, charWidth %d, startX %d, startY %d\n", text_length, font_char_width, start_x, start_y);
    #endif
    Paint_DrawString_EN(start_x, start_y, pString, font, WHITE, BLACK);
    display(frame);
}

void display_values(sFONT* font, sFONT* unit_font, sFONT* large_font, UBYTE *frame, struct reading* reading, char* temp_unit) {
    uint char_width = font->Width;
    uint unit_char_width = unit_font->Width;
    uint large_char_width = large_font->Width;
    uint text_char_height_diff = (font->Height - unit_font->Height);

    char *temp_text  = prepare_info_text(temp_unit == "F" ? convert_temp(reading->temperature) : reading->temperature, 1);
    char *temp_decimal_text = prepare_info_text(reading->temperature, 4);
    uint t_start_x = TEMP_START + TEMP_WIDTH/2 - (((strlen(temp_text)+strlen(temp_decimal_text)+1) * large_char_width)/2);
    uint point_start_x = t_start_x + strlen(temp_text) * large_char_width + large_char_width/4;
    uint decimal_point_radius = ceil((float)large_font->Height/15.0);
    uint degree_start_x = point_start_x + decimal_point_radius + large_char_width + large_char_width/4;
    Paint_ClearWindows(TEMP_START, START_LINE_TEMP, TEMP_START + TEMP_WIDTH, START_LINE_TEMP + large_font->Height, WHITE);
    Paint_ClearWindows(HUMIDITY_START, START_LINE_OTHER, HUMIDITY_START+HUMIDITY_WIDTH, START_LINE_OTHER + font->Height, WHITE);
    Paint_ClearWindows(PRESSURE_START, START_LINE_OTHER, PRESSURE_START+PRESSURE_WIDTH, START_LINE_OTHER + font->Height, WHITE);

    //print temperature info with
    Paint_DrawString_EN(t_start_x, START_LINE_TEMP, temp_text, large_font, WHITE, BLACK);
    Paint_DrawCircle(point_start_x, START_LINE_TEMP + large_font->Height - 3*decimal_point_radius, decimal_point_radius, BLACK, 1, DRAW_FILL_FULL);
    Paint_DrawString_EN(point_start_x + decimal_point_radius, START_LINE_TEMP, temp_decimal_text, large_font, WHITE, BLACK);
    Paint_DrawCircle(degree_start_x, START_LINE_TEMP + (large_font->Height/3), ceil((float)large_font->Height/10.0), BLACK, 2, DRAW_FILL_EMPTY);
    Paint_DrawString_EN(degree_start_x + ceil(((float)large_font->Height/10.0)/2), START_LINE_TEMP, temp_unit, large_font, WHITE, BLACK);
    
    //print humidity
    char *humidity_text = prepare_info_text(reading->humidity, 3);
    char *humidity_unit_text =  "%";
    uint h_start_x = HUMIDITY_START + HUMIDITY_WIDTH/2 - ((strlen(humidity_text)*char_width+strlen(humidity_unit_text)*unit_char_width)/2);
    Paint_DrawString_EN(h_start_x, START_LINE_OTHER, humidity_text, font, WHITE, BLACK);
    Paint_DrawString_EN(h_start_x + strlen(humidity_text)*char_width + ceil((float)unit_char_width/4), START_LINE_OTHER, humidity_unit_text, font, WHITE, BLACK);

    //print pressure
    char *pressure_text = prepare_info_text(reading->pressure, 2);
    char *pressure_unit_text = "hPa";
    uint p_start_x = PRESSURE_START + PRESSURE_WIDTH/2 - ((strlen(pressure_text)*char_width+strlen(pressure_unit_text)*unit_char_width)/2);
    Paint_DrawString_EN(p_start_x, START_LINE_OTHER, pressure_text, font, WHITE, BLACK);
    Paint_DrawString_EN(p_start_x + strlen(pressure_text)*char_width + ceil((float)unit_char_width/4), START_LINE_OTHER + text_char_height_diff, pressure_unit_text, unit_font, WHITE, BLACK);

    #if defined(DEBUG) || defined(DEBUG_EPD)
        printf("tStartX %d, hStartX %d, pStartX %d\n", t_start_x, h_start_x, p_start_x);
    #endif

    free(temp_text);
    free(temp_decimal_text);
    free(humidity_text);
    free(pressure_text);
}

void display_voltage(uint16_t voltage_value) {
    #if defined(DEBUG) || defined(DEBUG_EPD)
        printf("voltage_value %d\n", voltage_value);
    #endif

    #ifdef BAT_RAW_VALUE
        int voltage_len = snprintf(NULL, 0, "%.3fV", (float)voltage_value/1000.0);
        char *voltage_text = malloc(voltage_len + 1);
        snprintf(voltage_text, voltage_len + 1, "%.3fV", (float)voltage_value/1000.0);
        Paint_ClearWindows(SCREEN_HEIGHT - (voltage_len * SMALL_FONT->Width), 0, SCREEN_HEIGHT, SMALL_FONT->Height, WHITE);
        Paint_DrawString_EN(SCREEN_HEIGHT - (voltage_len * SMALL_FONT->Width), 0, voltage_text, SMALL_FONT, WHITE, BLACK);
        free(voltage_text);
        return;
    #else
        float percentage = (float)(voltage_value - BAT_MIN)/(float)(BAT_MAX - BAT_MIN);
        if (percentage > 1.) {
            percentage = 1.;
        }
        if (percentage < 0.) {
            percentage = 0.;
        }
        int voltage_length = snprintf(NULL, 0, "%.0f%%", percentage * 100);
        char *voltage_text = malloc(voltage_length + 1);
        snprintf(voltage_text, voltage_length + 1, "%.0f%%", percentage * 100);
        int battery_start_y = 2;
        int battery_width = BATTERY_FONT->Width * 6;
        int battery_height = battery_start_y + SMALL_FONT->Height;
        int battery_start_x = SCREEN_HEIGHT - 5 - battery_width;
        int voltage_text_length = voltage_length * BATTERY_FONT->Width;
        int percentage_start_x = battery_start_x + (battery_width - voltage_text_length)/2;
        int used_part = battery_width - (int)ceil((float)battery_width * percentage);
        Paint_ClearWindows(battery_start_x, battery_start_y, SCREEN_HEIGHT - 4, battery_height, WHITE); //battery section
        Paint_DrawRectangle(battery_start_x, battery_start_y, SCREEN_HEIGHT - 4, battery_height, BLACK, DOT_PIXEL_1X1, DRAW_FILL_FULL); //battery inside 
        Paint_DrawRectangle(SCREEN_HEIGHT - 4, ((battery_height-6)/2), SCREEN_HEIGHT - 1, ((battery_height-6)/2) + 6, BLACK, DOT_PIXEL_1X1, used_part > 0 ? DRAW_FILL_EMPTY : DRAW_FILL_FULL); //battery point
        int usedPartX = battery_start_x + 1 + battery_width - used_part;
        int percentageStartY = battery_start_y + ((battery_height - battery_start_y)-(BATTERY_FONT->Height))/2;
        int percentageEndX = percentage_start_x + voltage_text_length;
        uint16_t percentageForeground = percentage_start_x > usedPartX ? WHITE : BLACK;
        uint16_t percentageBackground = percentage_start_x > usedPartX ? BLACK : WHITE;
        if (percentage_start_x > usedPartX || percentageEndX < usedPartX) {
            if (used_part > 0) {
                Paint_DrawRectangle(usedPartX, battery_start_y+1, SCREEN_HEIGHT - 5, battery_height-1, WHITE, DOT_PIXEL_1X1, DRAW_FILL_FULL); //battery used part 
            }
            Paint_DrawString_EN(percentage_start_x, percentageStartY, voltage_text, BATTERY_FONT, percentageForeground, percentageBackground);
        } else {
            size_t i = 0;
            if (used_part > 0) {
                //recalculate used part start to fit with the end of a character
                int charStartX = percentage_start_x;
                int charEndX = percentage_start_x + BATTERY_FONT->Width;
                for(int x = 0;x < voltage_length;x++) {
                    if (charStartX <= usedPartX && charEndX >= usedPartX) {
                        usedPartX = usedPartX-charStartX < charEndX-usedPartX ? charStartX : charEndX;
                        break;
                    }
                    charStartX = charEndX;
                    charEndX += BATTERY_FONT->Width;
                }
                Paint_DrawRectangle(usedPartX, battery_start_y+1, SCREEN_HEIGHT - 5, battery_height-1, WHITE, DOT_PIXEL_1X1, DRAW_FILL_FULL); //battery used part 
            }
            percentageEndX = percentage_start_x + BATTERY_FONT->Width;
            while (voltage_text[i] != '\0') {
                percentageForeground = percentage_start_x >= usedPartX ? BLACK : WHITE;
                percentageBackground = percentage_start_x >= usedPartX ? WHITE : BLACK;
                Paint_DrawChar(percentage_start_x, percentageStartY, voltage_text[i], BATTERY_FONT, percentageForeground, percentageBackground);
                percentage_start_x = percentageEndX;
                percentageEndX += BATTERY_FONT->Width;
                i++;
            }
        }
        free(voltage_text);
    #endif
}

void display_error(char* message, uint8_t *frame) {
    Paint_Clear(WHITE);
    display_center(LARGE_FONT, message, frame);
    sleep_screen();
}

void display_options(sFONT* header_font, sFONT* option_font, UBYTE *frame, struct options* settings, uint selected_option, bool full_refresh) {
    #if defined(DEBUG) || defined(DEBUG_OPTIONS)
        printf("Display options: sleep_selected %d, temp_selected %d\r\n", selected_option == OPTION_SLEEP ? 1:0, selected_option == OPTION_TEMP ? 1 : 0);
    #endif

    uint option_header_start_y = 5;
    uint option_line_y = option_header_start_y + header_font->Height + 5;
    uint label_column_start_x = 15;
    uint value_column_start_x = label_column_start_x + 15 * option_font->Width;

    if (full_refresh) {
        Paint_ClearWindows(0, 0, SCREEN_HEIGHT, SCREEN_WIDTH, WHITE);
        const char* header_text = "USTAWIENIA";
        uint option_header_start_x = floor((EPD_3IN7_HEIGHT - (strlen(header_text)*header_font->Width)) / 2);
        Paint_DrawString_EN(option_header_start_x, option_header_start_y, header_text, header_font, WHITE, BLACK);
        Paint_DrawString_EN(label_column_start_x, option_line_y, "Aktualizacja", option_font, WHITE, BLACK);
        option_line_y += (option_font->Height + 2);
        Paint_DrawString_EN(label_column_start_x, option_line_y, "Temperatura", option_font, WHITE, BLACK);
        option_line_y += (option_font->Height + 2);
        Paint_DrawString_EN(label_column_start_x, option_line_y, "Data", option_font, WHITE, BLACK);
        option_line_y += (option_font->Height + 2);
        Paint_DrawString_EN(label_column_start_x, option_line_y, "Godzina", option_font, WHITE, BLACK);
        option_line_y += (option_font->Height + 2);
        option_line_y = option_header_start_y + header_font->Height + 5;
    } else {
        Paint_ClearWindows(value_column_start_x, option_line_y, SCREEN_HEIGHT, SCREEN_WIDTH, WHITE);
    }
    
    const char* current_temp_option = temp_options[settings->temp_unit];
    uint wait_value = (wait_time_options[settings->wait_time] > 90 ? wait_time_options[settings->wait_time] / 60 : wait_time_options[settings->wait_time]);
    char *current_sleep_option = malloc(5 * sizeof(char));
    sprintf(current_sleep_option, "%d %s", wait_value, wait_time_options[settings->wait_time] > 90 ? "m" : "s");
    char *current_day_option = malloc(2 * sizeof(char));
    sprintf(current_day_option, "%.2d", settings->date);
    char *current_month_option = malloc(2 * sizeof(char));
    sprintf(current_month_option, "%.2d", settings->month);
    char *current_year_option = malloc(4 * sizeof(char));
    sprintf(current_year_option, "20%.2d", settings->year);
    char *current_hour_option = malloc(4 * sizeof(char));
    sprintf(current_hour_option, "%.2d", settings->hour);
    char *current_minute_option = malloc(4 * sizeof(char));
    sprintf(current_minute_option, "%.2d", settings->minute);

    Paint_DrawString_EN(value_column_start_x, option_line_y, current_sleep_option, option_font, selected_option == OPTION_SLEEP ? BLACK : WHITE, selected_option == OPTION_SLEEP ? WHITE : BLACK);
    option_line_y += (option_font->Height + 2);
    Paint_DrawString_EN(value_column_start_x, option_line_y, current_temp_option, option_font, selected_option == OPTION_TEMP ? BLACK : WHITE, selected_option == OPTION_TEMP ? WHITE : BLACK);
    option_line_y += (option_font->Height + 2);
    Paint_DrawString_EN(value_column_start_x, option_line_y, current_day_option, option_font, selected_option == OPTION_DATE_DAY ? BLACK : WHITE, selected_option == OPTION_DATE_DAY ? WHITE : BLACK);
    Paint_DrawString_EN(value_column_start_x + strlen(current_day_option) * option_font->Width, option_line_y, "/", option_font, WHITE, BLACK);
    Paint_DrawString_EN(value_column_start_x + (strlen(current_day_option)+1) * option_font->Width, option_line_y, current_month_option, option_font, selected_option == OPTION_DATE_MONTH ? BLACK : WHITE, selected_option == OPTION_DATE_MONTH ? WHITE : BLACK);
    Paint_DrawString_EN(value_column_start_x + (strlen(current_day_option)+strlen(current_month_option)+1) * option_font->Width, option_line_y, "/", option_font, WHITE, BLACK);
    Paint_DrawString_EN(value_column_start_x +  (strlen(current_day_option)+strlen(current_month_option)+2) * option_font->Width, option_line_y, current_year_option, option_font, selected_option == OPTION_DATE_YEAR ? BLACK : WHITE, selected_option == OPTION_DATE_YEAR ? WHITE : BLACK);
    option_line_y += (option_font->Height + 2);
    Paint_DrawString_EN(value_column_start_x, option_line_y, current_hour_option, option_font, selected_option == OPTION_TIME_HOUR ? BLACK : WHITE, selected_option == OPTION_TIME_HOUR ? WHITE : BLACK);
    Paint_DrawString_EN(value_column_start_x + strlen(current_hour_option) * option_font->Width, option_line_y, ":", option_font, WHITE, BLACK);
    Paint_DrawString_EN(value_column_start_x + (strlen(current_hour_option)+1) * option_font->Width, option_line_y, current_minute_option, option_font, selected_option == OPTION_TIME_MINUTE ? BLACK : WHITE, selected_option == OPTION_TIME_MINUTE ? WHITE : BLACK);

    free(current_sleep_option);
    free(current_day_option);
    free(current_month_option);
    free(current_year_option);
    free(current_hour_option);
    free(current_minute_option);
}

void set_background(UBYTE *frame, const unsigned char* background) {
    Paint_SelectImage(frame);
    Paint_Clear(WHITE);
    COLOR_SCALE == 2 ? Paint_DrawBitMap(background) : Paint_DrawBitMap_4Gray(background, SCREEN_HEIGHT, SCREEN_WIDTH);
}

int32_t convert_temp(int32_t temp) {
    #if defined(DEBUG) || defined(DEBUG_DISPLAY)
        printf("Convert %d\r\n", temp);
    #endif
    return (int32_t)floor((float)temp * 1.8) + 3200;
}