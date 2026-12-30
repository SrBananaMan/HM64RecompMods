#include "modding.h"
#include "recompconfig.h"
#include "recompui.h"

#include "common.h"
#include "game/animals.h"
#include "game/game.h"
#include "game/gameStatus.h"
#include "game/items.h"
#include "game/npc.h"
#include "game/overlayScreens.h"
#include "game/player.h"
#include "game/time.h"
#include "game/weather.h"

RECOMP_IMPORT("*", void recomp_run_ui_callbacks());

#define REFRESH_TICKS 15

#define TAB_PLAYER 0
#define TAB_TIME 1
#define TAB_MONEY 2
#define TAB_FARM 3
#define TAB_RANCH 4
#define TAB_TOWN 5
#define TAB_PROGRESS 6
#define TAB_COUNT 7

static const char* tab_names[TAB_COUNT] = {
    "Player", "Time", "Money", "Farm", "Ranch", "Town", "Progress"
};

#define MAX_SECTIONS 4
static const int tab_section_counts[TAB_COUNT] = { 2, 2, 3, 3, 3, 4, 3 };
static const char* tab_section_names[TAB_COUNT][MAX_SECTIONS] = {
    { "Condition", "Tools" },
    { "Date & Time", "Weather" },
    { "Wallet", "Shipping Totals", "Crops Shipped" },
    { "Crop Seeds", "Other Seeds", "Supplies" },
    { "Livestock", "Chickens", "Pets" },
    { "Bachelorettes (* = ready)", "Family", "Rivals", "Townsfolk" },
    { "Collection", "House Extensions", "Milestones" },
};

static RecompuiContext stats_context;
static RecompuiResource stats_root;
static RecompuiResource stats_window;
static RecompuiResource open_button;
static RecompuiResource title_row;
static RecompuiResource tab_row;
static RecompuiResource content_area;
static RecompuiResource title_label;
static RecompuiResource hide_button;
static RecompuiResource tab_buttons[TAB_COUNT];
static RecompuiResource tab_panels[TAB_COUNT];
static RecompuiResource section_bodies[TAB_COUNT][MAX_SECTIONS];

static int stats_initialized = 0;
static int stats_visible = 1;
static int current_tab = TAB_PLAYER;
static int refresh_counter = 0;
static int menu_shown_state = -1;
static float window_left = 48.0f;
static float window_top = 48.0f;

static RecompuiColor modal_color = { 8, 7, 13, 230 };
static RecompuiColor border_color = { 255, 255, 255, 51 };
static RecompuiColor title_color = { 185, 125, 242, 255 };
static RecompuiColor text_color = { 255, 255, 255, 255 };
static RecompuiColor active_tab_bg = { 185, 125, 242, 51 };
static RecompuiColor inactive_tab_bg = { 255, 255, 255, 13 };

static RecompuiColor header_colors[5] = {
    {  23, 214, 232, 255 }, // cyan
    { 120, 224, 143, 255 }, // green
    { 242, 201,  76, 255 }, // gold
    { 185, 125, 242, 255 }, // purple
    { 242, 139, 178, 255 }, // pink
};


static void append_char(char* buffer, int* cursor, int max, char value) {
    if (*cursor < max - 1) {
        buffer[*cursor] = value;
        *cursor += 1;
        buffer[*cursor] = '\0';
    }
}

static void append_text(char* buffer, int* cursor, int max, const char* text) {
    while (*text != '\0') {
        append_char(buffer, cursor, max, *text);
        text++;
    }
}

static void append_u32(char* buffer, int* cursor, int max, u32 value) {
    char digits[10];
    int digit_count = 0;

    if (value == 0) {
        append_char(buffer, cursor, max, '0');
        return;
    }

    while (value != 0 && digit_count < 10) {
        digits[digit_count] = (char)('0' + (value % 10));
        value /= 10;
        digit_count++;
    }

    while (digit_count > 0) {
        digit_count--;
        append_char(buffer, cursor, max, digits[digit_count]);
    }
}

static void append_two_digits(char* buffer, int* cursor, int max, u32 value) {
    append_char(buffer, cursor, max, (char)('0' + ((value / 10) % 10)));
    append_char(buffer, cursor, max, (char)('0' + (value % 10)));
}

static void append_named_value(char* buffer, int* cursor, int max, const char* name, u32 value) {
    append_text(buffer, cursor, max, name);
    append_text(buffer, cursor, max, ": ");
    append_u32(buffer, cursor, max, value);
}

static void append_ratio(char* buffer, int* cursor, int max, const char* name, u32 value, u32 total) {
    append_text(buffer, cursor, max, name);
    append_text(buffer, cursor, max, ": ");
    append_u32(buffer, cursor, max, value);
    append_char(buffer, cursor, max, '/');
    append_u32(buffer, cursor, max, total);
}

static void append_yes_no(char* buffer, int* cursor, int max, const char* name, int on) {
    append_text(buffer, cursor, max, name);
    append_text(buffer, cursor, max, ": ");
    append_text(buffer, cursor, max, on ? "Yes" : "No");
}

static void append_affection(char* buffer, int* cursor, int max, const char* name, u8 index) {
    append_named_value(buffer, cursor, max, name, npcAffection[index]);
    if (index <= KAREN && npcAffection[index] >= MARRIAGE_READY_AFFECTION_THRESHOLD) {
        append_char(buffer, cursor, max, '*');
    }
}

static const char* season_name(u8 season) {
    switch (season) {
        case SPRING: return "Spring";
        case SUMMER: return "Summer";
        case AUTUMN: return "Fall";
        case WINTER: return "Winter";
        default: return "Unknown";
    }
}

static const char* weather_name(u8 weather) {
    switch (weather) {
        case SUNNY: return "Sunny";
        case RAIN: return "Rain";
        case SNOW: return "Snow";
        case TYPHOON: return "Typhoon";
        default: return "Unknown";
    }
}

static const char* day_name(u8 day) {
    switch (day) {
        case SUNDAY: return "Sunday";
        case MONDAY: return "Monday";
        case TUESDAY: return "Tuesday";
        case WEDNESDAY: return "Wednesday";
        case THURSDAY: return "Thursday";
        case FRIDAY: return "Friday";
        case SATURDAY: return "Saturday";
        default: return "Unknown";
    }
}

static const char* wife_name(u8 wife) {
    switch (wife) {
        case MARIA: return "Maria";
        case POPURI: return "Popuri";
        case ELLI: return "Elli";
        case ANN: return "Ann";
        case KAREN: return "Karen";
        default: return "Unknown";
    }
}

static void append_time(char* buffer, int* cursor, int max) {
    u32 hour = gHour;
    u32 display_hour;

    if (hour == 0) {
        display_hour = 12;
    } else if (hour > 12) {
        display_hour = hour - 12;
    } else {
        display_hour = hour;
    }

    append_u32(buffer, cursor, max, display_hour);
    append_char(buffer, cursor, max, ':');
    append_two_digits(buffer, cursor, max, gMinutes);
    append_char(buffer, cursor, max, ' ');
    append_text(buffer, cursor, max, hour < 12 ? "AM" : "PM");
}

static u32 bit_count(u32 bits) {
    u32 count = 0;
    while (bits != 0) {
        count += bits & 1;
        bits >>= 1;
    }
    return count;
}

static int config_on(const char* key) {
    return recomp_get_config_u32(key) == 0;
}

static void setup_row(RecompuiResource row) {
    recompui_set_width(row, 100.0f, UNIT_PERCENT);
    recompui_set_display(row, DISPLAY_FLEX);
    recompui_set_flex_direction(row, FLEX_DIRECTION_ROW);
    recompui_set_justify_content(row, JUSTIFY_CONTENT_SPACE_BETWEEN);
    recompui_set_align_items(row, ALIGN_ITEMS_CENTER);
    recompui_set_gap(row, 8.0f, UNIT_DP);
}

static void setup_panel(RecompuiResource panel) {
    recompui_set_width(panel, 100.0f, UNIT_PERCENT);
    recompui_set_display(panel, DISPLAY_FLEX);
    recompui_set_flex_direction(panel, FLEX_DIRECTION_COLUMN);
    recompui_set_justify_content(panel, JUSTIFY_CONTENT_FLEX_START);
    recompui_set_align_items(panel, ALIGN_ITEMS_FLEX_START);
}

static void create_section_header(RecompuiResource parent, const char* name, RecompuiColor* color) {
    RecompuiResource label = recompui_create_label(stats_context, parent, name, LABELSTYLE_NORMAL);
    recompui_set_color(label, color);
    recompui_set_font_size(label, 22.0f, UNIT_DP);
    recompui_set_font_weight(label, 700);
    recompui_set_line_height(label, 30.0f, UNIT_DP);
    recompui_set_margin_top(label, 8.0f, UNIT_DP);
}

static RecompuiResource create_section_body(RecompuiResource parent) {
    RecompuiResource label = recompui_create_label(stats_context, parent, "", LABELSTYLE_SMALL);
    recompui_set_color(label, &text_color);
    recompui_set_font_size(label, 20.0f, UNIT_DP);
    recompui_set_line_height(label, 27.0f, UNIT_DP);
    recompui_set_padding_left(label, 12.0f, UNIT_DP);
    return label;
}

static void set_section(int tab, int section, const char* text) {
    recompui_set_text(section_bodies[tab][section], text);
}

static void set_tab_button_style(RecompuiResource button, int active) {
    recompui_set_background_color(button, active ? &active_tab_bg : &inactive_tab_bg);
    recompui_set_border_color(button, active ? &title_color : &border_color);
    recompui_set_color(button, active ? &title_color : &text_color);
}

static void show_current_tab(void) {
    for (int i = 0; i < TAB_COUNT; i++) {
        recompui_set_display(tab_panels[i], i == current_tab ? DISPLAY_FLEX : DISPLAY_NONE);
        set_tab_button_style(tab_buttons[i], i == current_tab);
    }
}

static void set_window_visible(int visible) {
    stats_visible = visible;
    recompui_set_visibility(stats_window, visible ? VISIBILITY_VISIBLE : VISIBILITY_HIDDEN);
    recompui_set_visibility(open_button, visible ? VISIBILITY_HIDDEN : VISIBILITY_VISIBLE);
}

// Mod config to turn off the window
static void set_menu_enabled(int enabled) {
    if (enabled) {
        set_window_visible(stats_visible);
    } else {
        recompui_set_visibility(stats_window, VISIBILITY_HIDDEN);
        recompui_set_visibility(open_button, VISIBILITY_HIDDEN);
    }
}

static void move_window(void) {
    recompui_set_left(stats_window, window_left, UNIT_DP);
    recompui_set_top(stats_window, window_top, UNIT_DP);
}

// Callbacks
static void tab_button_pressed(RecompuiResource resource, const RecompuiEventData* event, void* userdata) {
    if (event->type != UI_EVENT_CLICK) {
        return;
    }

    for (int i = 0; i < TAB_COUNT; i++) {
        if (resource == tab_buttons[i]) {
            current_tab = i;
            break;
        }
    }

    show_current_tab();
}

static void hide_button_pressed(RecompuiResource resource, const RecompuiEventData* event, void* userdata) {
    if (event->type == UI_EVENT_CLICK) {
        set_window_visible(0);
    }
}

static void open_button_pressed(RecompuiResource resource, const RecompuiEventData* event, void* userdata) {
    if (event->type == UI_EVENT_CLICK) {
        set_window_visible(1);
    }
}

static void stats_init(void) {
    if (stats_initialized) {
        return;
    }

    stats_context = recompui_create_context();
    recompui_open_context(stats_context);
    recompui_set_context_captures_input(stats_context, 0);
    recompui_set_context_captures_mouse(stats_context, 1);

    stats_root = recompui_context_root(stats_context);
    recompui_set_position(stats_root, POSITION_ABSOLUTE);
    recompui_set_top(stats_root, 0, UNIT_DP);
    recompui_set_right(stats_root, 0, UNIT_DP);
    recompui_set_bottom(stats_root, 0, UNIT_DP);
    recompui_set_left(stats_root, 0, UNIT_DP);
    recompui_set_width_auto(stats_root);
    recompui_set_height_auto(stats_root);
    recompui_set_padding(stats_root, 0.0f, UNIT_DP);
    recompui_set_flex_direction(stats_root, FLEX_DIRECTION_ROW);
    recompui_set_justify_content(stats_root, JUSTIFY_CONTENT_FLEX_START);
    recompui_set_align_items(stats_root, ALIGN_ITEMS_FLEX_START);

    open_button = recompui_create_button(stats_context, stats_root, "Stats", BUTTONSTYLE_PRIMARY);
    recompui_set_position(open_button, POSITION_ABSOLUTE);
    recompui_set_left(open_button, 48.0f, UNIT_DP);
    recompui_set_top(open_button, 48.0f, UNIT_DP);
    recompui_set_text_align(open_button, TEXT_ALIGN_CENTER);
    recompui_set_visibility(open_button, VISIBILITY_HIDDEN);
    recompui_register_callback(open_button, open_button_pressed, NULL);

    stats_window = recompui_create_element(stats_context, stats_root);
    recompui_set_position(stats_window, POSITION_ABSOLUTE);
    move_window();
    recompui_set_width(stats_window, 780.0f, UNIT_DP);
    recompui_set_max_width(stats_window, 68.0f, UNIT_PERCENT);
    recompui_set_display(stats_window, DISPLAY_FLEX);
    recompui_set_flex_direction(stats_window, FLEX_DIRECTION_COLUMN);
    recompui_set_justify_content(stats_window, JUSTIFY_CONTENT_FLEX_START);
    recompui_set_align_items(stats_window, ALIGN_ITEMS_FLEX_START);
    recompui_set_padding(stats_window, 18.0f, UNIT_DP);
    recompui_set_gap(stats_window, 12.0f, UNIT_DP);
    recompui_set_border_width(stats_window, 1.1f, UNIT_DP);
    recompui_set_border_radius(stats_window, 16.0f, UNIT_DP);
    recompui_set_border_color(stats_window, &border_color);
    recompui_set_background_color(stats_window, &modal_color);

    title_row = recompui_create_element(stats_context, stats_window);
    setup_row(title_row);

    title_label = recompui_create_label(stats_context, title_row, "Stats", LABELSTYLE_LARGE);
    recompui_set_color(title_label, &title_color);
    recompui_set_font_size(title_label, 30.0f, UNIT_DP);
    recompui_set_font_weight(title_label, 700);
    recompui_set_text_align(title_label, TEXT_ALIGN_LEFT);
    recompui_set_flex_grow(title_label, 1.0f);

    hide_button = recompui_create_button(stats_context, title_row, "Hide", BUTTONSTYLE_SECONDARY);
    recompui_set_font_size(hide_button, 19.0f, UNIT_DP);
    recompui_set_padding_top(hide_button, 8.0f, UNIT_DP);
    recompui_set_padding_bottom(hide_button, 8.0f, UNIT_DP);
    recompui_set_padding_left(hide_button, 16.0f, UNIT_DP);
    recompui_set_padding_right(hide_button, 16.0f, UNIT_DP);
    recompui_set_text_align(hide_button, TEXT_ALIGN_CENTER);
    recompui_register_callback(hide_button, hide_button_pressed, NULL);

    tab_row = recompui_create_element(stats_context, stats_window);
    setup_row(tab_row);
    recompui_set_justify_content(tab_row, JUSTIFY_CONTENT_FLEX_START);

    for (int i = 0; i < TAB_COUNT; i++) {
        tab_buttons[i] = recompui_create_button(stats_context, tab_row, tab_names[i], BUTTONSTYLE_SECONDARY);
        recompui_set_font_size(tab_buttons[i], 15.0f, UNIT_DP);
        recompui_set_letter_spacing(tab_buttons[i], 0.5f, UNIT_DP);
        // Even tab bar: every button grows to an equal share of the row so the
        // text can be centered and the longest label ("Progress") isn't cramped.
        recompui_set_flex_grow(tab_buttons[i], 1.0f);
        recompui_set_flex_basis(tab_buttons[i], 0.0f, UNIT_DP);
        recompui_set_padding_top(tab_buttons[i], 8.0f, UNIT_DP);
        recompui_set_padding_bottom(tab_buttons[i], 8.0f, UNIT_DP);
        recompui_set_padding_left(tab_buttons[i], 4.0f, UNIT_DP);
        recompui_set_padding_right(tab_buttons[i], 4.0f, UNIT_DP);
        recompui_set_text_align(tab_buttons[i], TEXT_ALIGN_CENTER);
        recompui_register_callback(tab_buttons[i], tab_button_pressed, NULL);
    }

    content_area = recompui_create_element(stats_context, stats_window);
    recompui_set_width(content_area, 100.0f, UNIT_PERCENT);
    recompui_set_min_height(content_area, 330.0f, UNIT_DP);
    recompui_set_display(content_area, DISPLAY_FLEX);
    recompui_set_flex_direction(content_area, FLEX_DIRECTION_COLUMN);

    for (int i = 0; i < TAB_COUNT; i++) {
        tab_panels[i] = recompui_create_element(stats_context, content_area);
        setup_panel(tab_panels[i]);
        recompui_set_gap(tab_panels[i], 2.0f, UNIT_DP);
        for (int s = 0; s < tab_section_counts[i]; s++) {
            create_section_header(tab_panels[i], tab_section_names[i][s], &header_colors[s % 5]);
            section_bodies[i][s] = create_section_body(tab_panels[i]);
        }
    }

    show_current_tab();
    set_window_visible(stats_visible);
    recompui_close_context(stats_context);
    recompui_show_context(stats_context);

    stats_initialized = 1;
}

// Tabs

static void build_player(void) {
    char t[512];
    int c;

    c = 0; t[0] = '\0';
    append_ratio(t, &c, sizeof(t), "Stamina", gPlayer.currentStamina, gMaximumStamina);
    append_text(t, &c, sizeof(t), "\n");
    append_ratio(t, &c, sizeof(t), "Fatigue", gPlayer.fatigueCounter, MAX_FATIGUE_POINTS);
    append_text(t, &c, sizeof(t), " | ");
    append_ratio(t, &c, sizeof(t), "Happiness", gHappiness, MAX_HAPPINESS);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Sick Days", gSickDays);
    append_text(t, &c, sizeof(t), " | ");
    append_ratio(t, &c, sizeof(t), "Alcohol Tol.", gAlcoholTolerance, MAX_ALCOHOL_TOLERANCE);
    set_section(TAB_PLAYER, 0, t);

    c = 0; t[0] = '\0';
    append_named_value(t, &c, sizeof(t), "Sickle", getToolLevel(SICKLE));
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Hoe", getToolLevel(HOE));
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Axe", getToolLevel(AX));
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Hammer", getToolLevel(HAMMER));
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Watering Can", getToolLevel(WATERING_CAN));
    set_section(TAB_PLAYER, 1, t);
}

static void build_time(void) {
    char t[256];
    int c;

    c = 0; t[0] = '\0';
    append_text(t, &c, sizeof(t), "Time: ");
    append_time(t, &c, sizeof(t));
    append_text(t, &c, sizeof(t), "\nDay: ");
    append_text(t, &c, sizeof(t), day_name(gDayOfWeek));
    append_text(t, &c, sizeof(t), "\nDate: ");
    append_text(t, &c, sizeof(t), season_name(gSeason));
    append_char(t, &c, sizeof(t), ' ');
    append_u32(t, &c, sizeof(t), gDayOfMonth);
    append_text(t, &c, sizeof(t), ", Year ");
    append_u32(t, &c, sizeof(t), gYear);
    set_section(TAB_TIME, 0, t);

    c = 0; t[0] = '\0';
    append_text(t, &c, sizeof(t), "Today: ");
    append_text(t, &c, sizeof(t), weather_name(gWeather));
    append_text(t, &c, sizeof(t), "\nForecast: ");
    append_text(t, &c, sizeof(t), weather_name(gForecast));
    append_text(t, &c, sizeof(t), "\nTomorrow: ");
    append_text(t, &c, sizeof(t), season_name(gSeasonTomorrow));
    set_section(TAB_TIME, 1, t);
}

static void build_money(void) {
    char t[384];
    int c;

    c = 0; t[0] = '\0';
    append_named_value(t, &c, sizeof(t), "Gold", gGold);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Lumber", gLumber);
    set_section(TAB_MONEY, 0, t);

    c = 0; t[0] = '\0';
    append_named_value(t, &c, sizeof(t), "Today's Bin", dailyShippingBinValue);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Total Crops", gTotalCropsShipped);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Eggs", gTotalEggsShipped);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Milk", gTotalMilkShipped);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Fish", totalFishCaught);
    set_section(TAB_MONEY, 1, t);

    c = 0; t[0] = '\0';
    append_named_value(t, &c, sizeof(t), "Turnip", totalTurnipsShipped);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Potato", totalPotatoesShipped);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Cabbage", totalCabbageShipped);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Tomato", totalTomatoesShipped);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Corn", totalCornShipped);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Eggplant", totalEggplantsShipped);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Strawberry", totalStrawberriesShipped);
    set_section(TAB_MONEY, 2, t);
}

static void build_farm(void) {
    char t[384];
    int c;

    c = 0; t[0] = '\0';
    append_named_value(t, &c, sizeof(t), "Turnip", turnipSeedsQuantity);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Potato", potatoSeedsQuantity);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Cabbage", cabbageSeedsQuantity);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Tomato", tomatoSeedsQuantity);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Corn", cornSeedsQuantity);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Eggplant", eggplantSeedsQuantity);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Strawberry", strawberrySeedsQuantity);
    set_section(TAB_FARM, 0, t);

    c = 0; t[0] = '\0';
    append_named_value(t, &c, sizeof(t), "Grass", grassSeedsQuantity);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Moondrop", moondropSeedsQuantity);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Pink Cat", pinkCatMintSeedsQuantity);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Blue Mist", blueMistSeedsQuantity);
    set_section(TAB_FARM, 1, t);

    c = 0; t[0] = '\0';
    append_named_value(t, &c, sizeof(t), "Fodder", fodderQuantity);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Chicken Feed", chickenFeedQuantity);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Watering Can Uses", wateringCanUses);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Grass Tiles", gTotalGrassTiles);
    set_section(TAB_FARM, 2, t);
}

static void build_ranch(void) {
    char t[384];
    int c;

    c = 0; t[0] = '\0';
    append_named_value(t, &c, sizeof(t), "Cows", getTotalCowsCount());
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Sheep", getTotalSheepCount());
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Pregnant", getTotalPregnantFamAnimals());
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Avg Affection", gAverageFarmAnimalAffection);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Animals Lost", deadAnimalCount);
    set_section(TAB_RANCH, 0, t);

    c = 0; t[0] = '\0';
    append_named_value(t, &c, sizeof(t), "Total", getTotalChickenCount());
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Healthy", getHealthyChickenCount());
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Eggs", getChickenEggCount());
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Incubating", getIncubatingEggCount());
    set_section(TAB_RANCH, 1, t);

    c = 0; t[0] = '\0';
    append_named_value(t, &c, sizeof(t), "Dog Affection", dogInfo.affection);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Best Race", dogInfo.bestRacePlacement);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Horse Affection", horseInfo.affection);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Best Race", horseInfo.bestRacePlacement);
    append_text(t, &c, sizeof(t), "\n");
    append_yes_no(t, &c, sizeof(t), "Horse Grown", horseInfo.grown);
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Horse Age", horseInfo.age);
    set_section(TAB_RANCH, 2, t);
}

static void build_town(void) {
    char t[512];
    int c;

    c = 0; t[0] = '\0';
    append_affection(t, &c, sizeof(t), "Maria", MARIA);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Popuri", POPURI);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Elli", ELLI);
    append_text(t, &c, sizeof(t), "\n");
    append_affection(t, &c, sizeof(t), "Ann", ANN);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Karen", KAREN);
    set_section(TAB_TOWN, 0, t);

    c = 0; t[0] = '\0';
    if (checkLifeEventBit(MARRIED)) {
        append_text(t, &c, sizeof(t), "Married to ");
        append_text(t, &c, sizeof(t), wife_name(gWife));
        append_text(t, &c, sizeof(t), "\nAnniversary: ");
        append_text(t, &c, sizeof(t), season_name(anniversarySeason));
        append_char(t, &c, sizeof(t), ' ');
        append_u32(t, &c, sizeof(t), anniversaryDate);
        if (checkLifeEventBit(HAVE_BABY)) {
            append_text(t, &c, sizeof(t), "\n");
            append_named_value(t, &c, sizeof(t), "Baby Age", gBabyAge);
            append_text(t, &c, sizeof(t), " | ");
            append_named_value(t, &c, sizeof(t), "Baby Affection", npcAffection[BABY]);
        }
    } else {
        append_text(t, &c, sizeof(t), "Not married");
    }
    set_section(TAB_TOWN, 1, t);

    c = 0; t[0] = '\0';
    append_affection(t, &c, sizeof(t), "Harris", HARRIS);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Gray", GRAY);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Jeff", JEFF);
    append_text(t, &c, sizeof(t), "\n");
    append_affection(t, &c, sizeof(t), "Cliff", CLIFF);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Kai", KAI);
    set_section(TAB_TOWN, 2, t);

    c = 0; t[0] = '\0';
    append_affection(t, &c, sizeof(t), "Mayor", MAYOR);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Lillia", LILLIA);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Basil", BASIL);
    append_text(t, &c, sizeof(t), "\n");
    append_affection(t, &c, sizeof(t), "Ellen", ELLEN);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Doug", DOUG);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Gotz", GOTZ);
    append_text(t, &c, sizeof(t), "\n");
    append_affection(t, &c, sizeof(t), "Sasha", SASHA);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Kent", KENT);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Stu", STU);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "May", MAY);
    append_text(t, &c, sizeof(t), "\n");
    append_affection(t, &c, sizeof(t), "Rick", RICK);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Pastor", PASTOR);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Saibara", SAIBARA);
    append_text(t, &c, sizeof(t), "\n");
    append_affection(t, &c, sizeof(t), "Duke", DUKE);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Greg", GREG);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Barley", BARLEY);
    append_text(t, &c, sizeof(t), " | ");
    append_affection(t, &c, sizeof(t), "Mrs Mana", MRS_MANA);
    set_section(TAB_TOWN, 3, t);
}

static void build_progress(void) {
    char t[384];
    int c;

    c = 0; t[0] = '\0';
    append_named_value(t, &c, sizeof(t), "Recipes", getAcquiredRecipesTotal());
    append_text(t, &c, sizeof(t), " | ");
    append_ratio(t, &c, sizeof(t), "Photos", bit_count(albumBits), 16);
    append_text(t, &c, sizeof(t), "\n");
    append_named_value(t, &c, sizeof(t), "Power Nuts", bit_count(acquiredPowerNutBits));
    append_text(t, &c, sizeof(t), " | ");
    append_named_value(t, &c, sizeof(t), "Medals", medalBalance);
    set_section(TAB_PROGRESS, 0, t);

    c = 0; t[0] = '\0';
    append_yes_no(t, &c, sizeof(t), "Kitchen", checkLifeEventBit(HAVE_KITCHEN));
    append_text(t, &c, sizeof(t), " | ");
    append_yes_no(t, &c, sizeof(t), "Bathroom", checkLifeEventBit(HAVE_BATHROOM));
    append_text(t, &c, sizeof(t), " | ");
    append_yes_no(t, &c, sizeof(t), "Stairs", checkLifeEventBit(HAVE_STAIRS));
    append_text(t, &c, sizeof(t), "\n");
    append_yes_no(t, &c, sizeof(t), "Greenhouse", checkLifeEventBit(HAVE_GREENHOUSE));
    append_text(t, &c, sizeof(t), " | ");
    append_yes_no(t, &c, sizeof(t), "Log Terrace", checkLifeEventBit(HAVE_LOG_TERRACE));
    append_text(t, &c, sizeof(t), "\n");
    append_yes_no(t, &c, sizeof(t), "Baby Bed", checkLifeEventBit(HAVE_BABY_BED));
    append_text(t, &c, sizeof(t), " | ");
    append_yes_no(t, &c, sizeof(t), "Cabinet", checkLifeEventBit(HAVE_CABINET));
    set_section(TAB_PROGRESS, 1, t);

    c = 0; t[0] = '\0';
    append_yes_no(t, &c, sizeof(t), "Married", checkLifeEventBit(MARRIED));
    append_text(t, &c, sizeof(t), " | ");
    append_yes_no(t, &c, sizeof(t), "Baby", checkLifeEventBit(HAVE_BABY));
    append_text(t, &c, sizeof(t), " | ");
    append_yes_no(t, &c, sizeof(t), "Horse", checkLifeEventBit(HAVE_HORSE));
    append_text(t, &c, sizeof(t), "\n");
    append_yes_no(t, &c, sizeof(t), "Bridge", checkLifeEventBit(BRIDGE_COMPLETED));
    append_text(t, &c, sizeof(t), " | ");
    append_yes_no(t, &c, sizeof(t), "Hot Springs", checkLifeEventBit(HOT_SPRINGS_COMPLETED));
    append_text(t, &c, sizeof(t), " | ");
    append_yes_no(t, &c, sizeof(t), "Ocarina", checkLifeEventBit(HAVE_OCARINA));
    append_text(t, &c, sizeof(t), "\n");
    append_ratio(t, &c, sizeof(t), "Spirit Assistants", numberOfSpiritFestivalAssistantsRecruited, 3);
    set_section(TAB_PROGRESS, 2, t);
}

static void stats_update(void) {
    recompui_open_context(stats_context);

    build_player();
    build_time();
    build_money();
    build_farm();
    build_ranch();
    build_town();
    build_progress();

    show_current_tab();
    recompui_close_context(stats_context);
}

RECOMP_HOOK("gfxRetraceCallback")
void StatsDisplay_OnFrame(int pendingGfx) {
    stats_init();

    recomp_run_ui_callbacks();

    int show_menu = config_on("stats_show_menu");
    if (show_menu != menu_shown_state) {
        menu_shown_state = show_menu;
        recompui_open_context(stats_context);
        set_menu_enabled(show_menu);
        recompui_close_context(stats_context);
    }

    if (!show_menu) {
        return;
    }

    if (!stats_visible) {
        return;
    }

    if (refresh_counter > 0) {
        refresh_counter--;
        return;
    }

    stats_update();
    refresh_counter = REFRESH_TICKS;
}
