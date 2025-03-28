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
sFONT* LARGE_DATA_FONT;
sFONT* LARGE_FONT;
sFONT* SMALL_FONT;
sFONT* BATTERY_FONT;
sFONT* OPTION_FONT;
uint16_t MAX_PARTIAL_REFRESH;
static UBYTE *Frame;
UWORD Imagesize;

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

UBYTE* init_display()
{
    if(DEV_Module_Init()!=0){
        printf("Failed to init the display\r\n");
        return Frame;
    }
    printf("Initialize display %d\r\n", DISPLAY);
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
        Imagesize = ((SCREEN_WIDTH % 8 == 0)? (SCREEN_WIDTH / 8 ): (SCREEN_WIDTH / 8 + 1)) * SCREEN_HEIGHT;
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
        DATA_FONT = &Font40;
        LARGE_DATA_FONT = &Font72;
        LARGE_FONT = &Font40;
        OPTION_FONT = &Font20;
        SMALL_FONT = &Font16;
        BATTERY_FONT = &Font12;
        ROTATION = 270;
        COLOR_SCALE = 4;
        START_LINE_TEMP = 30;
        START_LINE_OTHER = 220;
        MAX_PARTIAL_REFRESH = 5;
        Imagesize = ((SCREEN_WIDTH % 4 == 0)? (SCREEN_WIDTH / 4 ): (SCREEN_WIDTH / 4 + 1)) * SCREEN_HEIGHT;
        EPD_3IN7_4Gray_Init();
        EPD_3IN7_4Gray_Clear();
        if (COLOR_SCALE == 2) {
            EPD_3IN7_1Gray_Init();
            EPD_3IN7_1Gray_Clear();
        }
    #endif

    if((Frame = (UBYTE *)malloc(Imagesize)) == NULL) {
        printf("Failed to apply for black memory...\r\n");
        return Frame;
    }
    Paint_NewImage(Frame, SCREEN_WIDTH, SCREEN_HEIGHT, ROTATION, WHITE);
    Paint_SelectImage(Frame);
    Paint_SetScale(COLOR_SCALE);
    Paint_Clear(WHITE);
    display(Frame);
    DEV_Delay_ms(100);
    return Frame;
}

void display(UBYTE *Frame) {
    if (screen_sleeping) {
        wake_up_screen();
    }
    #if DISPLAY == D2IN9_V2
        EPD_2IN9_V2_Display(Frame);
    #elif DISPLAY == D3IN7
        COLOR_SCALE == 2 ? EPD_3IN7_1Gray_Display(Frame) : EPD_3IN7_4Gray_Display(Frame);
    #endif
    DEV_Delay_ms(100);
}

void display_part(UBYTE *Frame) {
    if (screen_sleeping) {
        wake_up_screen();
    }
    #if DISPLAY == D2IN9_V2
        EPD_2IN9_V2_Display_Partial(Frame);
    #elif DISPLAY == D3IN7
        COLOR_SCALE == 2 ? EPD_3IN7_1Gray_Display_Part(Frame, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT) : EPD_3IN7_4Gray_Display(Frame);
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
    char *format = "%.0f%s";

    if (type == 1) {
        if (converted < 0 && converted > -0.1) {//prevent displaying -0
            converted = 0.;
        }
        unit = "";
    }
    if (type == 2) {
        unit = "hPa";
    }
    if (type == 3) {
        unit = "%";
    }
    if (type == 4) {
        converted = ( (int)(floor( fabs( converted ) * 10 ) ) ) % 10;
        unit = "";
    }
    
    int len = snprintf(NULL, 0, format, converted, unit);
    char *result = malloc(len + 1);
    snprintf(result, len + 1, format, converted, unit);

    return result;
}


void display_center(sFONT* Font, char * pString, UBYTE *Frame) {
    int fontCharWidth = Font->Width;
    int fontHeight = Font->Height;
    int textLength = strlen(pString);
    uint16_t startX = (SCREEN_HEIGHT / 2) - ((textLength * fontCharWidth) / 2);
    uint16_t startY = (SCREEN_WIDTH / 2) - (fontHeight / 2);
    #ifdef DEBUG 
        printf("textLength %d, charWidth %d, startX %d, startY %d\n", textLength, fontCharWidth, startX, startY);
    #endif
    Paint_DrawString_EN(startX, startY, pString, Font, WHITE, BLACK);
    display(Frame);
}

void display_values(sFONT* Font, sFONT* LargeFont, UBYTE *Frame, struct reading *reading) {
    uint charWidth = Font->Width;
    uint largeCharWidth = LargeFont->Width;

    char *tempText  = prepare_info_text(reading->temperature, 1);
    char *tempDecimalText = prepare_info_text(reading->temperature, 4);
    char *humidityText = prepare_info_text(reading->humidity, 3);
    char *pressureText = prepare_info_text(reading->pressure, 2);
    uint tStartX = TEMP_START + TEMP_WIDTH/2 - (((strlen(tempText)+strlen(tempDecimalText)+1) * largeCharWidth)/2);
    uint hStartX = HUMIDITY_START + HUMIDITY_WIDTH/2 - ((strlen(humidityText)*charWidth)/2);
    uint pStartX = PRESSURE_START + PRESSURE_WIDTH/2 - ((strlen(pressureText)*charWidth)/2);
    #ifdef DEBUG 
        printf("tStartX %d, hStartX %d, pStartX %d\n", tStartX, hStartX, pStartX);
    #endif
    
    uint pointStartX = tStartX + strlen(tempText) * largeCharWidth + largeCharWidth/4;
    uint decimalPointRadius = ceil((float)LargeFont->Height/15.0);
    uint degreeStartX = pointStartX + decimalPointRadius + largeCharWidth + largeCharWidth/4;
    Paint_ClearWindows(TEMP_START, START_LINE_TEMP, TEMP_START + TEMP_WIDTH, START_LINE_TEMP + LargeFont->Height, WHITE);
    Paint_ClearWindows(HUMIDITY_START, START_LINE_OTHER, HUMIDITY_START+HUMIDITY_WIDTH, START_LINE_OTHER + Font->Height, WHITE);
    Paint_ClearWindows(PRESSURE_START, START_LINE_OTHER, PRESSURE_START+PRESSURE_WIDTH, START_LINE_OTHER + Font->Height, WHITE);

    //print temperature info with
    Paint_DrawString_EN(tStartX, START_LINE_TEMP, tempText, LargeFont, WHITE, BLACK);
    Paint_DrawCircle(pointStartX, START_LINE_TEMP + LargeFont->Height - 3*decimalPointRadius, decimalPointRadius, BLACK, 1, DRAW_FILL_FULL);
    Paint_DrawString_EN(pointStartX + decimalPointRadius, START_LINE_TEMP, tempDecimalText, LargeFont, WHITE, BLACK);
    Paint_DrawCircle(degreeStartX, START_LINE_TEMP + (LargeFont->Height/3), ceil((float)LargeFont->Height/10.0), BLACK, 2, DRAW_FILL_EMPTY);
    Paint_DrawString_EN(degreeStartX + ceil(((float)LargeFont->Height/10.0)/2), START_LINE_TEMP, "C", LargeFont, WHITE, BLACK);
    
    //print pressure and humidity
    Paint_DrawString_EN(hStartX, START_LINE_OTHER, humidityText, Font, WHITE, BLACK);
    Paint_DrawString_EN(pStartX, START_LINE_OTHER, pressureText, Font, WHITE, BLACK);
    free(tempText);
    free(tempDecimalText);
    free(humidityText);
    free(pressureText);
}

void display_voltage(uint16_t voltageValue) {
    #ifdef DEBUG
        printf("voltageValue %d\n", voltageValue);
    #endif

    #ifdef BAT_RAW_VALUE
        int voltage_len = snprintf(NULL, 0, "%.3fV", (float)voltageValue/1000.0);
        char *voltage_text = malloc(voltage_len + 1);
        snprintf(voltage_text, voltage_len + 1, "%.3fV", (float)voltageValue/1000.0);
        Paint_ClearWindows(SCREEN_HEIGHT - (voltage_len * SMALL_FONT->Width), 0, SCREEN_HEIGHT, SMALL_FONT->Height, WHITE);
        Paint_DrawString_EN(SCREEN_HEIGHT - (voltage_len * SMALL_FONT->Width), 0, voltage_text, SMALL_FONT, WHITE, BLACK);
        free(voltage_text);
        return;
    #else
        float percentage = (float)(voltageValue - BAT_MIN)/(float)(BAT_MAX - BAT_MIN);
        if (percentage > 1.) {
            percentage = 1.;
        }
        if (percentage < 0.) {
            percentage = 0.;
        }
        int voltageLength = snprintf(NULL, 0, "%.0f%%", percentage * 100);
        char *voltageText = malloc(voltageLength + 1);
        snprintf(voltageText, voltageLength + 1, "%.0f%%", percentage * 100);
        int batteryStartY = 2;
        int batteryWidth = BATTERY_FONT->Width * 6;
        int batteryHeight = batteryStartY + SMALL_FONT->Height;
        int batteryStartX = SCREEN_HEIGHT - 5 - batteryWidth;
        int voltageTextLength = voltageLength * BATTERY_FONT->Width;
        int percentageStartX = batteryStartX + (batteryWidth - voltageTextLength)/2;
        int usedPart = batteryWidth - (int)ceil((float)batteryWidth * percentage);
        Paint_ClearWindows(batteryStartX, batteryStartY, SCREEN_HEIGHT - 4, batteryHeight, WHITE); //battery section
        Paint_DrawRectangle(batteryStartX, batteryStartY, SCREEN_HEIGHT - 4, batteryHeight, BLACK, DOT_PIXEL_1X1, DRAW_FILL_FULL); //battery inside 
        Paint_DrawRectangle(SCREEN_HEIGHT - 4, ((batteryHeight-6)/2), SCREEN_HEIGHT - 1, ((batteryHeight-6)/2) + 6, BLACK, DOT_PIXEL_1X1, usedPart > 0 ? DRAW_FILL_EMPTY : DRAW_FILL_FULL); //battery point
        int usedPartX = batteryStartX + 1 + batteryWidth - usedPart;
        int percentageStartY = batteryStartY + ((batteryHeight - batteryStartY)-(BATTERY_FONT->Height))/2;
        int percentageEndX = percentageStartX + voltageTextLength;
        uint16_t percentageForeground = percentageStartX > usedPartX ? WHITE : BLACK;
        uint16_t percentageBackground = percentageStartX > usedPartX ? BLACK : WHITE;
        if (percentageStartX > usedPartX || percentageEndX < usedPartX) {
            if (usedPart > 0) {
                Paint_DrawRectangle(usedPartX, batteryStartY+1, SCREEN_HEIGHT - 5, batteryHeight-1, WHITE, DOT_PIXEL_1X1, DRAW_FILL_FULL); //battery used part 
            }
            Paint_DrawString_EN(percentageStartX, percentageStartY, voltageText, BATTERY_FONT, percentageForeground, percentageBackground);
        } else {
            size_t i = 0;
            if (usedPart > 0) {
                //recalculate used part start to fit with the end of a character
                int charStartX = percentageStartX;
                int charEndX = percentageStartX + BATTERY_FONT->Width;
                for(int x = 0;x < voltageLength;x++) {
                    if (charStartX <= usedPartX && charEndX >= usedPartX) {
                        usedPartX = usedPartX-charStartX < charEndX-usedPartX ? charStartX : charEndX;
                        break;
                    }
                    charStartX = charEndX;
                    charEndX += BATTERY_FONT->Width;
                }
                Paint_DrawRectangle(usedPartX, batteryStartY+1, SCREEN_HEIGHT - 5, batteryHeight-1, WHITE, DOT_PIXEL_1X1, DRAW_FILL_FULL); //battery used part 
            }
            percentageEndX = percentageStartX + BATTERY_FONT->Width;
            while (voltageText[i] != '\0') {
                percentageForeground = percentageStartX >= usedPartX ? BLACK : WHITE;
                percentageBackground = percentageStartX >= usedPartX ? WHITE : BLACK;
                Paint_DrawChar(percentageStartX, percentageStartY, voltageText[i], BATTERY_FONT, percentageForeground, percentageBackground);
                percentageStartX = percentageEndX;
                percentageEndX += BATTERY_FONT->Width;
                i++;
            }
        }
        free(voltageText);
    #endif
}

void display_error(char* message, uint8_t *Frame) {
    Paint_Clear(WHITE);
    display_center(LARGE_FONT, message, Frame);
    sleep_screen();
}

void set_background(UBYTE *Frame, const unsigned char* background) {
    Paint_SelectImage(Frame);
    Paint_Clear(WHITE);
    display(Frame);
    COLOR_SCALE == 2 ? Paint_DrawBitMap(background) : Paint_DrawBitMap_4Gray(background, SCREEN_HEIGHT, SCREEN_WIDTH);
    display(Frame);
}