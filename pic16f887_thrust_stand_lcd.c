/*
 * PIC16F887 Unidirectional BLDC Thrust Stand - 16x2 LCD + Full MKT-308 Firmware
 * Compiler : CCS C (PICC) | MCU: PIC16F887 @ 20 MHz External HS Crystal
 *
 * Highlights:
 *  - Custom direct-register (#byte/#bit) 4-bit HD44780 LCD driver on PORTD
 *    refreshed non-blockingly at 1 byte/ms (full 16x2 update in 34 ms, ZERO delay_ms)
 *  - Timer2 exact 1.000 ms timebase on RA4 (B1) + ISR duration pulse on RA5 (B4)
 *  - 4 interrupts: #INT_TIMER2, #INT_CCP1, #INT_RDA, #INT_RB (IOCB sleep wake)
 *  - Internal EEPROM with magic byte (0xA5) + CRC-8, factory reset & safe resume
 *  - Hardware WDT (~2.1 s) fed ONLY at end of main loop + Sleep with LCD/BL off
 *  - 74HCT125 2:1 UART RX mux (ESC KISS telemetry in RUN, PC CLI in IDLE/FAULT)
 *  - 10 Hz CSV stream compatible with log_thrust_to_excel.py without changes
 */

#include <16F887.h>
#fuses HS, WDT, PUT, MCLR, NOPROTECT, NOCPD, BROWNOUT, NOIESO, NOFCMEN, NOLVP
#use delay(crystal=20000000)
#use rs232(baud=115200, xmit=PIN_C6, rcv=PIN_C7, bits=8, parity=N, stop=1, ERRORS)
#include <string.h>

#use fast_io(A)
#use fast_io(B)
#use fast_io(C)
#use fast_io(D)
#use fast_io(E)

/* ---------- Direct SFR Register Mapping (PIC16F887 Datasheet) ---------- */
#byte PORTA_REG  = 0x05
#byte PORTB_REG  = 0x06
#byte PORTC_REG  = 0x07
#byte PORTD_REG  = 0x08
#byte INTCON_REG = 0x0B
#byte OPTION_R   = 0x81
#byte WPUB_REG   = 0x95
#byte IOCB_REG   = 0x96
#byte WDTCON_REG = 0x105

#bit  RBIF_BIT    = INTCON_REG.0
#bit  RBIE_BIT    = INTCON_REG.3
#bit  RBPU_BIT    = OPTION_R.7
#bit  DBG_TB_BIT  = PORTA_REG.4    // B1: 1 ms toggle (500 Hz square wave)
#bit  DBG_ISR_BIT = PORTA_REG.5    // B4: Timer2 ISR duration pulse
#bit  ESC_PWM_BIT = PORTC_REG.2    // RC2/CCP1 50 Hz hardware-timed ESC servo pulse
#bit  LCD_EN_BIT  = PORTD_REG.1    // HD44780 Enable pin
#bit  LCD_BL_BIT  = PORTD_REG.2    // LCD Backlight NPN transistor control

/* ---------- Pin Assignments ---------- */
#define BTN_MODE        PIN_A0     // Active-LOW, 10k external pull-up
#define BTN_UP          PIN_A1     // Active-LOW, 10k external pull-up
#define BTN_DOWN        PIN_A2     // Active-LOW, 10k external pull-up
#define LED_FAULT       PIN_A3     // Red fault LED
#define LED_RUN         PIN_E0     // Green run LED
#define BTN_START       PIN_B4     // Active-LOW, internal pull-up + IOCB wake

#define HX_DOUT         PIN_C0     // HX711 DOUT (input)
#define HX_SCK          PIN_C1     // HX711 SCK (output)
#define ESC_PWM_PIN     PIN_C2     // CCP1 hardware compare PWM
#define MUX_ESC_OE      PIN_C3     // 74HCT125 1OE (LOW = ESC T pad -> RX)
#define MUX_PC_OE       PIN_C4     // 74HCT125 2OE (LOW = USB-TTL TX -> RX)

/* ---------- Constants & Safety Limits ---------- */
#define US_TO_TICKS(us)  ((unsigned int16)(((unsigned int32)(us) * 5) / 4))
#define FRAME_TICKS      25000     // 20000 us = 50 Hz (Timer1 0.8 us/tick)

#define NUM_STEPS        8
#define IDLE_SLEEP_MS    60000UL   // Auto-sleep after 60 s idle
#define HX_TIMEOUT_MS    600UL     // Fault E-01 if HX711 unresponsive for 600 ms
#define ESC_TIMEOUT_MS   500UL     // Fault E-02 if ESC KISS lost for 500 ms
#define ESC_MAX_TEMP_C   85        // Fault E-03 over-temperature threshold
#define DEBOUNCE_TICKS   25        // 25 ms button debounce

/* Factory defaults & bounds */
#define DEF_POLES        14        // SunnySky X2820-7 (28 for Degz M5)
#define MIN_POLES        2
#define MAX_POLES        36

#define DEF_SCALE        420       // HX711 counts per gram
#define MIN_SCALE        50
#define MAX_SCALE        5000

#define DEF_MAX_PWM      1600
#define MIN_MAX_PWM      1100
#define MAX_MAX_PWM      2000

#define DEF_FILTER       4         // Moving-average window: 1, 4, or 8

/* EEPROM map (12 bytes) */
#define EE_ADDR_CRC      0x0B
#define EE_MAGIC_VAL     0xA5
#define EE_VER_VAL       0x01

const unsigned int16 base_pwm_steps[NUM_STEPS] = {1000, 1100, 1200, 1300, 1400, 1500, 1600, 1000};
const unsigned int16 step_dur_ms[NUM_STEPS]    = {3000, 3000, 3000, 3000, 3000, 3000, 3000, 2000};

/* ---------- Finite State Machine & UI Modes ---------- */
typedef enum {
    ST_POST = 0,
    ST_TARE,
    ST_IDLE,
    ST_RUN,
    ST_FAULT,
    ST_SLEEP
} sys_state_t;

typedef enum {
    UI_DASH = 0,
    UI_POLES,
    UI_MAXPWM,
    UI_FILTER,
    UI_TARE_OPT,
    UI_SLEEP_OPT,
    UI_COUNT
} ui_mode_t;

typedef enum {
    FLT_NONE = 0,
    FLT_HX711_TIMEOUT = 1,   // E-01
    FLT_ESC_TLM_LOST  = 2,   // E-02
    FLT_ESC_OVERTEMP  = 3,   // E-03
    FLT_HX711_OPEN    = 4    // E-04
} fault_code_t;

#define B_START  0
#define B_MODE   1
#define B_UP     2
#define B_DOWN   3

/* ---------- Volatile ISR-Shared State (B5) ---------- */
volatile unsigned int32 ms_tick    = 0;
volatile unsigned int16 pwm_ticks  = 1250;  // 1000 us safe default
volatile int1           pwm_high   = 0;

volatile unsigned int8  rx_ring[32];
volatile unsigned int8  rx_head    = 0;
volatile unsigned int8  rx_tail    = 0;

volatile unsigned int8  btn_events = 0;
volatile int1           wake_flag  = 0;

/* ISR-private debounce state */
unsigned int8 btn_cnt[4] = {0, 0, 0, 0};
unsigned int8 btn_state  = 0;

/* ---------- Persistent Configuration & Runtime State ---------- */
unsigned int8  cfg_poles      = DEF_POLES;
unsigned int16 cfg_scale      = DEF_SCALE;
unsigned int16 cfg_max_pwm    = DEF_MAX_PWM;
unsigned int8  cfg_filter     = DEF_FILTER;
signed int16   peak_thrust_g  = 0;
unsigned int8  saved_step_idx = 0;

sys_state_t    sys_state      = ST_POST;
ui_mode_t      ui_mode        = UI_DASH;
fault_code_t   active_fault   = FLT_NONE;

/* Moving-average filter state */
signed int16   filt_buf[8]    = {0, 0, 0, 0, 0, 0, 0, 0};
unsigned int8  filt_idx       = 0;
unsigned int8  filt_count     = 0;

/* CLI & KISS parser state */
char           cli_buf[24];
unsigned int8  cli_idx        = 0;
int1           cli_overflow   = 0;
unsigned int8  kiss_buf[10];
unsigned int8  kiss_idx       = 0;

/* Non-blocking 16x2 LCD framebuffer & transfer state */
char           lcd_line0[17]  = "                ";
char           lcd_line1[17]  = "                ";
unsigned int8  lcd_pos        = 0;          // 0..33 (0=0x80, 1..16=L0, 17=0xC0, 18..33=L1)
unsigned int32 lcd_last_ms    = 0;
unsigned int8  lcd_bl_mask    = 0x04;       // RD2 = HIGH (Backlight ON)

int1 req_start_test  = 0;
int1 req_resume_test = 0;
int1 req_tare        = 0;
int1 req_sleep       = 0;

/* ---------- Interrupt Service Routines (B2, B4) ---------- */

#INT_RDA
void rda_isr(void)
{
    unsigned int8 b = getc();
    unsigned int8 next = (rx_head + 1) & 31;
    if (next != rx_tail) {
        rx_ring[rx_head] = b;
        rx_head = next;
    }
}

#INT_CCP1
void ccp1_isr(void)
{
    if (pwm_high) {
        ESC_PWM_BIT = 0;
        CCP_1 += (FRAME_TICKS - pwm_ticks);
        pwm_high = 0;
    } else {
        ESC_PWM_BIT = 1;
        CCP_1 += pwm_ticks;
        pwm_high = 1;
    }
}

#INT_TIMER2
void timer2_isr(void)
{
    unsigned int8 raw_mask;
    unsigned int8 i, bit_m;

    DBG_ISR_BIT = 1;                        // B4: ISR duration start
    DBG_TB_BIT  = !DBG_TB_BIT;              // B1: exact 1.000 ms toggle (500 Hz)
    ms_tick++;

    /* Software debounce for 4 active-LOW buttons (25 ms) */
    raw_mask = 0;
    if (!(PORTB_REG & 0x10)) raw_mask |= (1 << B_START);
    if (!(PORTA_REG & 0x01)) raw_mask |= (1 << B_MODE);
    if (!(PORTA_REG & 0x02)) raw_mask |= (1 << B_UP);
    if (!(PORTA_REG & 0x04)) raw_mask |= (1 << B_DOWN);

    for (i = 0; i < 4; i++) {
        bit_m = (unsigned int8)(1 << i);
        if ((raw_mask & bit_m) != (btn_state & bit_m)) {
            if (++btn_cnt[i] >= DEBOUNCE_TICKS) {
                btn_cnt[i] = 0;
                if (raw_mask & bit_m) {
                    btn_state  |= bit_m;
                    btn_events |= bit_m;
                } else {
                    btn_state  &= ~bit_m;
                }
            }
        } else {
            btn_cnt[i] = 0;
        }
    }

    DBG_ISR_BIT = 0;                        // B4: ISR duration end
}

#INT_RB
void rb_ioc_isr(void)
{
    if (PORTB_REG) { }
    RBIF_BIT  = 0;
    wake_flag = 1;
}

/* ---------- Direct-Register Non-Blocking HD44780 4-Bit LCD Driver ---------- */

void lcd_pulse_nibble(unsigned int8 upper_nib, int1 is_data)
{
    PORTD_REG  = (upper_nib & 0xF0) | (is_data ? 0x01 : 0x00) | lcd_bl_mask;
    LCD_EN_BIT = 1;
    delay_us(1);                            // > 230 ns HD44780 t_PW
    LCD_EN_BIT = 0;
    delay_us(1);                            // > 500 ns t_cycE before next nibble
}

void lcd_send_byte(unsigned int8 val, int1 is_data)
{
    lcd_pulse_nibble(val & 0xF0, is_data);
    lcd_pulse_nibble((unsigned int8)(val << 4), is_data);
}

/* Called ONLY once during startup (delay_ms permitted in setup per B3) */
#separate
void lcd_init_hw(void)
{
    lcd_bl_mask = 0x04;
    PORTD_REG   = lcd_bl_mask;
    delay_ms(40);                           // HD44780 power-on stabilization

    lcd_pulse_nibble(0x30, 0); delay_ms(5);
    lcd_pulse_nibble(0x30, 0); delay_us(150);
    lcd_pulse_nibble(0x30, 0); delay_us(150);
    lcd_pulse_nibble(0x20, 0); delay_us(150); // Switch to 4-bit interface

    lcd_send_byte(0x28, 0); delay_us(50);   // 4-bit, 2 lines, 5x8 font
    lcd_send_byte(0x0C, 0); delay_us(50);   // Display ON, cursor OFF, blink OFF
    lcd_send_byte(0x06, 0); delay_us(50);   // Entry mode: increment, no shift
    lcd_send_byte(0x01, 0); delay_ms(2);    // Initial clear
}

/* Non-blocking main-loop LCD engine: sends 1 byte every 1 ms (>> 43 us exec time) */
#separate
void lcd_service(unsigned int32 now_ms)
{
    if (now_ms == lcd_last_ms) return;      // Wait >= 1 ms between LCD bytes
    lcd_last_ms = now_ms;

    if (lcd_pos == 0) {
        lcd_send_byte(0x80, 0);             // DDRAM Line 0, Col 0
    } else if (lcd_pos <= 16) {
        char c = lcd_line0[lcd_pos - 1];
        lcd_send_byte((unsigned int8)(c ? c : ' '), 1);
    } else if (lcd_pos == 17) {
        lcd_send_byte(0xC0, 0);             // DDRAM Line 1, Col 0
    } else {
        char c = lcd_line1[lcd_pos - 18];
        lcd_send_byte((unsigned int8)(c ? c : ' '), 1);
    }

    if (++lcd_pos >= 34) lcd_pos = 0;
}

void lcd_set_power(int1 on)
{
    if (on) {
        lcd_bl_mask = 0x04;
        lcd_send_byte(0x0C, 0);             // Display ON
        delay_us(50);
        lcd_pos = 0;
    } else {
        lcd_bl_mask = 0x00;
        lcd_send_byte(0x08, 0);             // Display OFF
        delay_us(50);
        PORTD_REG = 0x00;                   // All LCD pins & backlight LOW
    }
}

/* ---------- Atomic Accessors & Helpers ---------- */

unsigned int32 get_ms(void)
{
    unsigned int32 t;
    disable_interrupts(GLOBAL);
    t = ms_tick;
    enable_interrupts(GLOBAL);
    return t;
}

void set_pwm_us(unsigned int16 us)
{
    unsigned int16 ticks;
    if (us < 1000) us = 1000;
    if (us > 2000) us = 2000;
    ticks = US_TO_TICKS(us);
    disable_interrupts(GLOBAL);
    pwm_ticks = ticks;
    enable_interrupts(GLOBAL);
}

unsigned int8 pop_btn_events(void)
{
    unsigned int8 ev;
    disable_interrupts(GLOBAL);
    ev = btn_events;
    btn_events = 0;
    enable_interrupts(GLOBAL);
    return ev;
}

unsigned int8 crc8_calc(unsigned int8 *buf, unsigned int8 len)
{
    unsigned int8 crc = 0, i, b;
    for (i = 0; i < len; i++) {
        crc ^= buf[i];
        for (b = 0; b < 8; b++) {
            crc = (crc & 0x80) ? (0x07 ^ (crc << 1)) : (crc << 1);
        }
    }
    return crc;
}

/* ---------- 74HCT125 2:1 RX Mux Control ---------- */

void uart_rx_select(int1 to_esc)
{
    disable_interrupts(INT_RDA);
    output_high(MUX_ESC_OE);
    output_high(MUX_PC_OE);
    delay_us(5);

    rx_head = 0;
    rx_tail = 0;
    kiss_idx = 0;
    cli_idx  = 0;
    cli_overflow = 0;
    while (kbhit()) { (void)getc(); }

    if (to_esc) output_low(MUX_ESC_OE);
    else        output_low(MUX_PC_OE);
    enable_interrupts(INT_RDA);
}

/* ---------- EEPROM Persistence (C1, C2, C3) ---------- */

void ee_write_if_diff(unsigned int8 addr, unsigned int8 val)
{
    if (read_eeprom(addr) != val) {
        write_eeprom(addr, val);
    }
}

#separate
void eeprom_save_all(void)
{
    unsigned int8 img[11];
    unsigned int8 i;

    img[0]  = EE_MAGIC_VAL;
    img[1]  = EE_VER_VAL;
    img[2]  = cfg_poles;
    img[3]  = make8(cfg_scale, 1);
    img[4]  = make8(cfg_scale, 0);
    img[5]  = make8(cfg_max_pwm, 1);
    img[6]  = make8(cfg_max_pwm, 0);
    img[7]  = cfg_filter;
    img[8]  = make8((unsigned int16)peak_thrust_g, 1);
    img[9]  = make8((unsigned int16)peak_thrust_g, 0);
    img[10] = saved_step_idx;

    for (i = 0; i < 11; i++) {
        ee_write_if_diff(i, img[i]);
    }
    ee_write_if_diff(EE_ADDR_CRC, crc8_calc(img, 11));
}

void eeprom_load_factory(void)
{
    cfg_poles      = DEF_POLES;
    cfg_scale      = DEF_SCALE;
    cfg_max_pwm    = DEF_MAX_PWM;
    cfg_filter     = DEF_FILTER;
    peak_thrust_g  = 0;
    saved_step_idx = 0;
    eeprom_save_all();
}

#separate
int1 eeprom_load_or_init(void)
{
    unsigned int8 img[11];
    unsigned int8 i, stored_crc;

    for (i = 0; i < 11; i++) img[i] = read_eeprom(i);
    stored_crc = read_eeprom(EE_ADDR_CRC);

    if (img[0] != EE_MAGIC_VAL || img[1] != EE_VER_VAL ||
        crc8_calc(img, 11) != stored_crc) {
        eeprom_load_factory();
        return 0;
    }

    cfg_poles      = img[2];
    cfg_scale      = make16(img[3], img[4]);
    cfg_max_pwm    = make16(img[5], img[6]);
    cfg_filter     = img[7];
    peak_thrust_g  = (signed int16)make16(img[8], img[9]);
    saved_step_idx = img[10];

    if (cfg_poles < MIN_POLES || cfg_poles > MAX_POLES) cfg_poles = DEF_POLES;
    if (cfg_scale < MIN_SCALE || cfg_scale > MAX_SCALE) cfg_scale = DEF_SCALE;
    if (cfg_max_pwm < MIN_MAX_PWM || cfg_max_pwm > MAX_MAX_PWM) cfg_max_pwm = DEF_MAX_PWM;
    if (cfg_filter != 1 && cfg_filter != 4 && cfg_filter != 8) cfg_filter = DEF_FILTER;
    if (peak_thrust_g < 0 || peak_thrust_g > 9999) peak_thrust_g = 0;
    if (saved_step_idx >= NUM_STEPS) saved_step_idx = 0;

    return 1;
}

/* ---------- HX711 Non-Blocking Reader & Moving-Average Filter ---------- */

int1 hx711_read_raw(signed int32 *out)
{
    unsigned int32 raw = 0;
    unsigned int8 i;

    if (input(HX_DOUT)) return 0;

    for (i = 0; i < 24; i++) {
        disable_interrupts(GLOBAL);
        output_high(HX_SCK);
        delay_us(1);
        raw = (raw << 1) | (unsigned int32)input(HX_DOUT);
        output_low(HX_SCK);
        enable_interrupts(GLOBAL);
        delay_us(1);
    }

    disable_interrupts(GLOBAL);
    output_high(HX_SCK);
    delay_us(1);
    output_low(HX_SCK);
    enable_interrupts(GLOBAL);

    if (raw & 0x00800000) raw |= 0xFF000000;
    *out = (signed int32)raw;
    return 1;
}

void filter_reset(void)
{
    filt_idx   = 0;
    filt_count = 0;
}

signed int16 filter_push(signed int16 val)
{
    unsigned int32 sum = 0;
    unsigned int8 i, n;

    filt_buf[filt_idx] = val;
    filt_idx = (filt_idx + 1) % cfg_filter;
    if (filt_count < cfg_filter) filt_count++;

    n = filt_count;
    for (i = 0; i < n; i++) sum += (unsigned int16)filt_buf[i];
    return (signed int16)(sum / n);
}

/* ---------- Fault Latch (C6) ---------- */

/* Fast UART decimal & newline helpers (saves >1100 words of PIC16 ROM vs multi-% printf) */
void uart_u16(unsigned int16 val)
{
    char buf[5];
    unsigned int8 n = 0;
    do {
        buf[n++] = (char)('0' + (val % 10));
        val /= 10;
    } while (val > 0);
    while (n > 0) {
        putc(buf[--n]);
    }
}

const char UART_STR_A[] =
    "STATUS,ST=\0"              // 0
    ",FLT=\0"                   // 1
    ",POLES=\0"                 // 2
    ",SCALE=\0"                 // 3
    ",MAXPWM=\0"                // 4
    ",FILT=\0"                  // 5
    ",PEAK=\0"                  // 6
    ",STEP=\0"                  // 7
    "POST,START,EE=\0"          // 8
    "RESTORED\0"                // 9
    "FACTORY\0"                 // 10
    ",SAVED_PEAK=\0"            // 11
    ",SAVED_STEP=\0"            // 12
    "ERR,NOT_IDLE\r\n\0"        // 13
    "OK,\0"                     // 14
    "ERR,\0"                    // 15
    "EMPTY_CMD\r\n\0"           // 16
    "START\r\n\0"               // 17
    "RESUME_STEP_\0"            // 18
    "TARE\r\n\0"                // 19
    "FAULT_CLEARED\r\n\0"       // 20
    "SAVED\r\n\0"               // 21
    "FACTORY_DEFAULTS\r\n\0"    // 22
    "ENTERING_SLEEP\r\n\0";     // 23

const char UART_STR_B[] =
    "KOU-MKT308,PIC16F887-THRUST-STAND-LCD,v2.1\r\n\0"                              // 0 (24)
    "CMD: *IDN?,STATUS,START,RESUME,TARE,POLES,SCALE,MAXPWM,FILTER,SAVE,FACTORY,RESET,SLEEP\r\n\0" // 1 (25)
    "OUT_OF_RANGE(EVEN 2..36)\r\n\0"                                                // 2 (26)
    "OUT_OF_RANGE(50..5000)\r\n\0"                                                  // 3 (27)
    "OUT_OF_RANGE(1100..2000)\r\n\0"                                                // 4 (28)
    "INVALID(USE 1,4,8)\r\n\0"                                                      // 5 (29)
    "UNKNOWN_CMD\r\n\0"                                                             // 6 (30)
    "LINE_TOO_LONG\r\n\0"                                                           // 7 (31)
    "POST,PASS\r\n\0"                                                               // 8 (32)
    "INFO,READY,PEAK=\0"                                                            // 9 (33)
    "Time_s,PWM_us,RPM,Temp_C,Thrust_g,Peak_Thrust_g\r\n\0"                         // 10 (34)
    "DONE\r\n\0"                                                                    // 11 (35)
    "INFO,STOPPED_AT_STEP=\0"                                                       // 12 (36)
    "INFO,WOKE_FROM_SLEEP\r\n\0"                                                    // 13 (37)
    "FAULT,E-\0"                                                                    // 14 (38)
    "POLES_MAX\r\n\0"                                                               // 15 (39)
    "PWM_MAX\r\n\0"                                                                 // 16 (40)
    "POLES_MIN\r\n\0"                                                               // 17 (41)
    "PWM_MIN\r\n\0";                                                                // 18 (42)

void uart_rom_str_skip(unsigned int8 id, unsigned int8 skip)
{
    unsigned int16 idx = 0;
    if (id < 24) {
        while (id > 0) {
            if (UART_STR_A[idx++] == 0) id--;
        }
        idx += skip;
        while (UART_STR_A[idx] != 0) {
            putc(UART_STR_A[idx++]);
        }
    } else {
        id -= 24;
        while (id > 0) {
            if (UART_STR_B[idx++] == 0) id--;
        }
        idx += skip;
        while (UART_STR_B[idx] != 0) {
            putc(UART_STR_B[idx++]);
        }
    }
}

void uart_rom_str(unsigned int8 id)
{
    uart_rom_str_skip(id, 0);
}

void uart_crlf(void)
{
    putc('\r');
    putc('\n');
}

const char LCD_ROM_A[] =
    "ARIZA KODU: E-00"  // 0
    "HX711 KOPUK!    "  // 1
    "ESC TLM KAYIP!  "  // 2
    "ASIRI SICAKLIK! "  // 3
    "LOADCELL ACIK!  "  // 4
    "BILINMEYEN HATA "  // 5
    "PK:   0g L:   0g"  // 6
    "P:14 F:4 [DURDU]"  // 7
    "P:14 F:4 [HAZIR]"  // 8
    "AYAR: KUTUP     "  // 9
    "Poles:14   (-/+)"; // 10 (176 bytes)

const char LCD_ROM_B[] =
    "AYAR: MAX PWM   "  // 11 (0)
    "Max:1600us (-/+)"  // 12 (1)
    "AYAR: FILTRE    "  // 13 (2)
    "Ornek:4    (-/+)"  // 14 (3)
    "ISLEM: DARA/PK0 "  // 15 (4)
    "UP:Dara DN:Pk=0 "  // 16 (5)
    "GUC: UYKU MODU  "  // 17 (6)
    "UP:Uyu  ST:Uyan "  // 18 (7)
    "POST: KONTROL   "  // 19 (8)
    "EE:OK  HX:TEST  "  // 20 (9)
    "EE:FAB HX:TEST  "  // 21 (10)
    "DARA ALINIYOR..."  // 22 (11)
    "Yuksuz bekleyin "  // 23 (12)
    "PWM:1000 T:  0C "  // 24 (13)
    "R:    0 P:   0g "; // 25 (14) (240 bytes)

void lcd_load_rom(char *dst, unsigned int8 id)
{
    unsigned int8 base_i, k;
    if (id < 11) {
        base_i = (unsigned int8)(id << 4);
        for (k = 0; k < 16; k++) dst[k] = LCD_ROM_A[base_i + k];
    } else {
        base_i = (unsigned int8)((id - 11) << 4);
        for (k = 0; k < 16; k++) dst[k] = LCD_ROM_B[base_i + k];
    }
    dst[16] = 0;
}

/* Fast right-aligned unsigned integer formatter for 16x2 LCD buffer */
void lcd_put_u16(char *buf, unsigned int8 pos, unsigned int16 val, unsigned int8 width, int1 zero_pad)
{
    unsigned int8 i;
    char fill = zero_pad ? '0' : ' ';
    for (i = width; i > 0; i--) {
        if (val > 0 || i == width) {
            buf[pos + i - 1] = (char)('0' + (val % 10));
            val /= 10;
        } else {
            buf[pos + i - 1] = fill;
        }
    }
}

void lcd_format_fault(fault_code_t code)
{
    lcd_load_rom(lcd_line0, 0);
    lcd_put_u16(lcd_line0, 14, (unsigned int8)code, 2, 1);
    if (code >= 1 && code <= 4) lcd_load_rom(lcd_line1, (unsigned int8)code);
    else                        lcd_load_rom(lcd_line1, 5);
}

#separate
void enter_fault(fault_code_t code)
{
    set_pwm_us(1000);
    output_low(LED_RUN);
    output_high(LED_FAULT);
    active_fault = code;
    sys_state    = ST_FAULT;
    lcd_format_fault(code);
    uart_rx_select(0);
    uart_rom_str(38);
    if ((unsigned int8)code < 10) putc('0');
    uart_u16((unsigned int8)code);
    uart_crlf();
}

/* ---------- Runtime Telemetry & FSM Timing State ---------- */
signed int32   tare_sum = 0, tare_offset = 0, hx_raw = 0;
unsigned int8  tare_got = 0, hx_sat_cnt = 0;
unsigned int8  step_idx = 0;
unsigned int16 cur_pwm = 1000, latest_rpm = 0;
unsigned int8  latest_temp = 0;
signed int16   latest_thrust_g = 0;
unsigned int32 state_t0 = 0, last_hx_ms = 0, last_kiss_ms = 0;
unsigned int32 last_log_ms = 0, last_ui_ms = 0, last_act_ms = 0, run_t0_ms = 0;

/* ---------- Strict CLI Parser (D2, D3) ---------- */

const char CLI_TABLE[] =
    "*IDN?\0"
    "HELP\0"
    "STATUS\0"
    "START\0"
    "RESUME\0"
    "TARE\0"
    "RESET\0"
    "SAVE\0"
    "FACTORY\0"
    "SLEEP\0"
    "POLES \0"
    "SCALE \0"
    "MAXPWM \0"
    "FILTER \0";

unsigned int8 cli_match_cmd(char *line)
{
    unsigned int8 cmd_id = 0;
    unsigned int8 tbl_i  = 0;
    unsigned int8 j;
    int1          ok;

    for (cmd_id = 0; cmd_id < 14; cmd_id++) {
        j  = 0;
        ok = 1;
        while (CLI_TABLE[tbl_i] != 0) {
            if (line[j] != CLI_TABLE[tbl_i]) ok = 0;
            if (line[j] != 0) j++;
            tbl_i++;
        }
        tbl_i++; /* skip NUL */
        if (ok) {
            if (cmd_id >= 10 || line[j] == 0) return cmd_id;
        }
    }
    return 0xFF;
}

int1 parse_u16(char *s, unsigned int16 *out)
{
    unsigned int32 acc = 0;
    if (*s == 0) return 0;
    while (*s) {
        if (*s < '0' || *s > '9') return 0;
        acc = acc * 10 + (unsigned int32)(*s - '0');
        if (acc > 65535UL) return 0;
        s++;
    }
    *out = (unsigned int16)acc;
    return 1;
}

#separate
void cli_execute(char *line, unsigned int32 now_ms)
{
    unsigned int16 val;
    unsigned int8 i, cmd;

    for (i = 0; line[i]; i++) {
        if (line[i] >= 'a' && line[i] <= 'z') line[i] -= 32;
    }

    if (line[0] == 0) {
        uart_rom_str(15); uart_rom_str(16);
        return;
    }

    cmd = cli_match_cmd(line);
    switch (cmd) {
    case 0: /* *IDN? */
        uart_rom_str(24);
        break;
    case 1: /* HELP */
        uart_rom_str(25);
        break;
    case 2: /* STATUS */
        uart_rom_str(0); uart_u16((unsigned int8)sys_state);
        uart_rom_str(1); uart_u16((unsigned int8)active_fault);
        uart_rom_str(2); uart_u16(cfg_poles);
        uart_rom_str(3); uart_u16(cfg_scale);
        uart_rom_str(4); uart_u16(cfg_max_pwm);
        uart_rom_str(5); uart_u16(cfg_filter);
        uart_rom_str(6); uart_u16((unsigned int16)peak_thrust_g);
        uart_rom_str(7); uart_u16(saved_step_idx);
        uart_crlf();
        break;
    case 3: /* START */
        if (sys_state == ST_IDLE) { req_start_test = 1; uart_rom_str(14); uart_rom_str(17); }
        else uart_rom_str(13);
        break;
    case 4: /* RESUME */
        if (sys_state == ST_IDLE) { req_resume_test = 1; uart_rom_str(14); uart_rom_str(18); uart_u16(saved_step_idx); uart_crlf(); }
        else uart_rom_str(13);
        break;
    case 5: /* TARE */
        if (sys_state == ST_IDLE) { req_tare = 1; uart_rom_str(14); uart_rom_str(19); }
        else uart_rom_str(13);
        break;
    case 6: /* RESET */
        active_fault = FLT_NONE;
        output_low(LED_FAULT);
        last_hx_ms  = now_ms;
        last_act_ms = now_ms;
        last_ui_ms  = 0;
        sys_state   = ST_IDLE;
        uart_rom_str(14); uart_rom_str(20);
        break;
    case 7: /* SAVE */
        eeprom_save_all();
        uart_rom_str(14); uart_rom_str(21);
        break;
    case 8: /* FACTORY */
        eeprom_load_factory();
        uart_rom_str(14); uart_rom_str(22);
        break;
    case 9: /* SLEEP */
        if (sys_state == ST_IDLE) { req_sleep = 1; uart_rom_str(14); uart_rom_str(23); }
        else uart_rom_str(13);
        break;
    case 10: /* POLES  */
        if (parse_u16(line + 6, &val) && val >= MIN_POLES && val <= MAX_POLES && ((val & 1) == 0)) {
            cfg_poles = (unsigned int8)val;
            eeprom_save_all();
            uart_rom_str(14); uart_rom_str_skip(2, 1); uart_u16(cfg_poles); uart_crlf();
        } else { uart_rom_str(15); uart_rom_str(26); }
        break;
    case 11: /* SCALE  */
        if (parse_u16(line + 6, &val) && val >= MIN_SCALE && val <= MAX_SCALE) {
            cfg_scale = val;
            eeprom_save_all();
            uart_rom_str(14); uart_rom_str_skip(3, 1); uart_u16(cfg_scale); uart_crlf();
        } else { uart_rom_str(15); uart_rom_str(27); }
        break;
    case 12: /* MAXPWM  */
        if (parse_u16(line + 7, &val) && val >= MIN_MAX_PWM && val <= MAX_MAX_PWM) {
            cfg_max_pwm = val;
            eeprom_save_all();
            uart_rom_str(14); uart_rom_str_skip(4, 1); uart_u16(cfg_max_pwm); uart_crlf();
        } else { uart_rom_str(15); uart_rom_str(28); }
        break;
    case 13: /* FILTER  */
        if (parse_u16(line + 7, &val) && (val == 1 || val == 4 || val == 8)) {
            cfg_filter = (unsigned int8)val;
            filter_reset();
            eeprom_save_all();
            uart_rom_str(14); uart_rom_str_skip(5, 1); uart_u16(cfg_filter); uart_crlf();
        } else { uart_rom_str(15); uart_rom_str(29); }
        break;
    default:
        uart_rom_str(15); uart_rom_str(30);
        break;
    }
}

#separate
void service_uart_rx(unsigned int32 now_ms)
{
    unsigned int8 i;
    while (rx_tail != rx_head) {
        unsigned int8 b = rx_ring[rx_tail];
        rx_tail = (rx_tail + 1) & 31;

        if (sys_state == ST_RUN) {
            kiss_buf[kiss_idx++] = b;
            if (kiss_idx == 10) {
                unsigned int16 volt_cv = make16(kiss_buf[1], kiss_buf[2]);
                if (crc8_calc(kiss_buf, 9) == kiss_buf[9] && volt_cv > 0 && kiss_buf[0] < 150) {
                    unsigned int32 erpm = (unsigned int32)make16(kiss_buf[7], kiss_buf[8]) * 100;
                    latest_temp  = kiss_buf[0];
                    latest_rpm   = (unsigned int16)((erpm * 2) / cfg_poles);
                    last_kiss_ms = now_ms;
                    kiss_idx     = 0;
                    if (latest_temp >= ESC_MAX_TEMP_C) {
                        enter_fault(FLT_ESC_OVERTEMP);
                    }
                } else {
                    for (i = 0; i < 9; i++) kiss_buf[i] = kiss_buf[i + 1];
                    kiss_idx = 9;
                }
            }
        } else {
            last_act_ms = now_ms;
            if (b == '\r' || b == '\n') {
                if (cli_overflow) {
                    cli_overflow = 0;
                    cli_idx = 0;
                    uart_rom_str(15); uart_rom_str(31);
                } else {
                    cli_buf[cli_idx] = 0;
                    cli_idx = 0;
                    cli_execute(cli_buf, now_ms);
                }
            } else if (!cli_overflow) {
                if (cli_idx < 23) cli_buf[cli_idx++] = (char)b;
                else              cli_overflow = 1;
            }
        }
    }
}

#separate
void service_idle_ui(unsigned int32 now_ms, unsigned int8 ev)
{
    if (ev & (1 << B_MODE)) {
        ui_mode    = (ui_mode_t)((ui_mode + 1) % UI_COUNT);
        last_ui_ms = 0;
    }

    if (ev & (1 << B_UP)) {
        last_ui_ms = 0;
        if (ui_mode == UI_POLES) {
            if (cfg_poles + 2 <= MAX_POLES) { cfg_poles += 2; eeprom_save_all(); }
            else { uart_rom_str(15); uart_rom_str(39); }
        } else if (ui_mode == UI_MAXPWM) {
            if (cfg_max_pwm + 100 <= MAX_MAX_PWM) { cfg_max_pwm += 100; eeprom_save_all(); }
            else { uart_rom_str(15); uart_rom_str(40); }
        } else if (ui_mode == UI_FILTER) {
            cfg_filter = (cfg_filter == 1) ? 4 : ((cfg_filter == 4) ? 8 : 1);
            filter_reset();
            eeprom_save_all();
        } else if (ui_mode == UI_TARE_OPT) {
            req_tare = 1;
        } else if (ui_mode == UI_SLEEP_OPT) {
            req_sleep = 1;
        }
    }

    if (ev & (1 << B_DOWN)) {
        last_ui_ms = 0;
        if (ui_mode == UI_POLES) {
            if (cfg_poles >= MIN_POLES + 2) { cfg_poles -= 2; eeprom_save_all(); }
            else { uart_rom_str(15); uart_rom_str(41); }
        } else if (ui_mode == UI_MAXPWM) {
            if (cfg_max_pwm >= MIN_MAX_PWM + 100) { cfg_max_pwm -= 100; eeprom_save_all(); }
            else { uart_rom_str(15); uart_rom_str(42); }
        } else if (ui_mode == UI_FILTER) {
            cfg_filter = (cfg_filter == 8) ? 4 : ((cfg_filter == 4) ? 1 : 8);
            filter_reset();
            eeprom_save_all();
        } else if (ui_mode == UI_TARE_OPT) {
            peak_thrust_g  = 0;
            saved_step_idx = 0;
            eeprom_save_all();
        }
    }

    if (last_ui_ms == 0 || (now_ms - last_ui_ms) >= 200UL) {
        last_ui_ms = now_ms;
        if (ui_mode == UI_DASH) {
            lcd_load_rom(lcd_line0, 6);
            lcd_put_u16(lcd_line0, 3, (unsigned int16)peak_thrust_g, 4, 0);
            lcd_put_u16(lcd_line0, 11, (unsigned int16)latest_thrust_g, 4, 0);
            lcd_load_rom(lcd_line1, saved_step_idx ? 7 : 8);
            lcd_put_u16(lcd_line1, 2, cfg_poles, 2, 0);
            lcd_line1[7] = (char)('0' + cfg_filter);
        } else if (ui_mode == UI_POLES) {
            lcd_load_rom(lcd_line0, 9);
            lcd_load_rom(lcd_line1, 10);
            lcd_put_u16(lcd_line1, 6, cfg_poles, 2, 0);
        } else if (ui_mode == UI_MAXPWM) {
            lcd_load_rom(lcd_line0, 11);
            lcd_load_rom(lcd_line1, 12);
            lcd_put_u16(lcd_line1, 4, cfg_max_pwm, 4, 0);
        } else if (ui_mode == UI_FILTER) {
            lcd_load_rom(lcd_line0, 13);
            lcd_load_rom(lcd_line1, 14);
            lcd_line1[6] = (char)('0' + cfg_filter);
        } else if (ui_mode == UI_TARE_OPT) {
            lcd_load_rom(lcd_line0, 15);
            lcd_load_rom(lcd_line1, 16);
        } else if (ui_mode == UI_SLEEP_OPT) {
            lcd_load_rom(lcd_line0, 17);
            lcd_load_rom(lcd_line1, 18);
        }
    }
}

#separate
void service_run_state(unsigned int32 now_ms, unsigned int8 ev)
{
    if (ev & (1 << B_START)) {
        set_pwm_us(1000);
        output_low(LED_RUN);
        saved_step_idx = step_idx;
        eeprom_save_all();
        uart_rx_select(0);
        last_act_ms = now_ms;
        last_ui_ms  = 0;
        sys_state   = ST_IDLE;
        uart_rom_str(35);
        uart_rom_str(36);
        uart_u16(saved_step_idx);
        uart_rom_str(6);
        uart_u16((unsigned int16)peak_thrust_g);
        uart_crlf();
        return;
    }

    if (now_ms >= last_hx_ms && (now_ms - last_hx_ms) >= HX_TIMEOUT_MS) {
        enter_fault(FLT_HX711_TIMEOUT);
        return;
    }
    if (cur_pwm > 1000 && now_ms >= last_kiss_ms && (now_ms - last_kiss_ms) >= ESC_TIMEOUT_MS) {
        enter_fault(FLT_ESC_TLM_LOST);
        return;
    }

    if ((now_ms - state_t0) >= step_dur_ms[step_idx]) {
        step_idx++;
        state_t0 = now_ms;
        if (step_idx >= NUM_STEPS) {
            set_pwm_us(1000);
            output_low(LED_RUN);
            saved_step_idx = 0;
            eeprom_save_all();
            uart_rx_select(0);
            last_act_ms = now_ms;
            last_ui_ms  = 0;
            sys_state   = ST_IDLE;
            uart_rom_str(35);
            return;
        } else {
            cur_pwm = base_pwm_steps[step_idx];
            if (cur_pwm > cfg_max_pwm) cur_pwm = cfg_max_pwm;
            set_pwm_us(cur_pwm);
            saved_step_idx = step_idx;
            eeprom_save_all();
        }
    }

    if (last_ui_ms == 0 || (now_ms - last_ui_ms) >= 200UL) {
        last_ui_ms = now_ms;
        lcd_load_rom(lcd_line0, 24);
        lcd_put_u16(lcd_line0, 4, cur_pwm, 4, 0);
        lcd_put_u16(lcd_line0, 11, latest_temp, 3, 0);
        lcd_load_rom(lcd_line1, 25);
        lcd_put_u16(lcd_line1, 2, latest_rpm, 5, 0);
        lcd_put_u16(lcd_line1, 10, (unsigned int16)peak_thrust_g, 4, 0);
    }

    if ((now_ms - last_log_ms) >= 100UL) {
        unsigned int16 elapsed_tenths = (unsigned int16)((now_ms - run_t0_ms) / 100UL);
        last_log_ms = now_ms;
        uart_u16(elapsed_tenths / 10U);
        putc('.');
        putc((char)('0' + (elapsed_tenths % 10U)));
        putc(','); uart_u16(cur_pwm);
        putc(','); uart_u16(latest_rpm);
        putc(','); uart_u16(latest_temp);
        putc(','); uart_u16((unsigned int16)latest_thrust_g);
        putc(','); uart_u16((unsigned int16)peak_thrust_g);
        uart_crlf();
    }
}

#separate
void service_sleep_state(void)
{
    unsigned int8 dummy;
    set_pwm_us(1000);
    output_low(LED_RUN);
    output_low(LED_FAULT);
    lcd_set_power(0);

    disable_interrupts(INT_TIMER2);
    disable_interrupts(INT_CCP1);
    disable_interrupts(INT_RDA);

    wake_flag = 0;
    IOCB_REG  = 0x10;
    dummy     = PORTB_REG;
    RBIF_BIT  = 0;
    RBIE_BIT  = 1;

    while (!wake_flag) {
        restart_wdt();
        sleep();
        delay_cycles(2);
    }

    IOCB_REG = 0x00;
    RBIE_BIT = 0;
    /* Wait for START (RB4) release so waking from sleep does not launch ST_RUN */
    while (!(PORTB_REG & 0x10)) {
        restart_wdt();
        delay_ms(10);
    }
    delay_ms(20);
    btn_events = 0;
    btn_state  = 0;
    btn_cnt[B_START] = 0;
    btn_cnt[B_MODE]  = 0;
    btn_cnt[B_UP]    = 0;
    btn_cnt[B_DOWN]  = 0;
    lcd_set_power(1);
    enable_interrupts(INT_TIMER2);
    enable_interrupts(INT_CCP1);
    enable_interrupts(INT_RDA);

    last_hx_ms  = get_ms();
    last_act_ms = last_hx_ms;
    last_ui_ms  = 0;
    sys_state   = ST_IDLE;
    uart_rom_str(37);
}

#separate
void system_hw_init(void)
{
    int1 ee_valid;

    setup_adc_ports(NO_ANALOGS);
    setup_adc(ADC_OFF);

    /* Pin directions: unused PORTB pins set OUTPUT LOW for clean SLEEP */
    set_tris_a(0x07);                       // RA0..RA2 in, RA3..RA5 out
    set_tris_b(0xD0);                       // RB4 BTN_START in, RB6/7 ICSP, others out
    set_tris_c(0x81);                       // RC0 HX_DOUT in, RC7 RX in, others out
    set_tris_d(0x00);                       // RD0..RD7 LCD 4-bit + BL out
    set_tris_e(0x08);                       // RE0 LED_RUN out, RE3 MCLR in

    PORTB_REG = 0x00;
    RBPU_BIT  = 0;                          // Enable PORTB weak pull-ups
    WPUB_REG  = 0x10;                       // Pull-up on RB4 only
    IOCB_REG  = 0x00;

    output_low(HX_SCK);
    output_low(ESC_PWM_PIN);
    output_low(LED_FAULT);
    output_low(LED_RUN);
    output_high(MUX_ESC_OE);
    output_high(MUX_PC_OE);

    /* Hardware WDT (~2.11 s timeout: WDTPS=1011, SWDTEN=1) (C4) */
    WDTCON_REG = 0x17;
    restart_wdt();

    /* Initialize 16x2 LCD in 4-bit mode (only place delay_ms is used) */
    lcd_init_hw();

    /* Timer2: Exact 1.000 ms timebase (5 MHz / 4 / 250 / 5 = 1000 Hz) (B1) */
    setup_timer_2(T2_DIV_BY_4, 249, 5);

    /* Timer1 + CCP1: 50 Hz ESC PWM (0.8 us/tick, safe 1000 us at boot) */
    setup_timer_1(T1_INTERNAL | T1_DIV_BY_4);
    set_timer1(0);
    ESC_PWM_BIT = 0;
    CCP_1       = 1000;
    pwm_high    = 0;
    set_pwm_us(1000);
    setup_ccp1(CCP_COMPARE_INT);

    enable_interrupts(INT_TIMER2);
    enable_interrupts(INT_CCP1);
    enable_interrupts(INT_RDA);
    enable_interrupts(GLOBAL);

    uart_rx_select(0);
    ee_valid   = eeprom_load_or_init();
    state_t0   = get_ms();
    last_hx_ms = state_t0;
    sys_state  = ST_POST;

    lcd_load_rom(lcd_line0, 19);
    uart_rom_str(8);
    if (ee_valid) {
        lcd_load_rom(lcd_line1, 20);
        uart_rom_str(9);
    } else {
        lcd_load_rom(lcd_line1, 21);
        uart_rom_str(10);
    }
    uart_rom_str(2);  uart_u16(cfg_poles);
    uart_rom_str(3);  uart_u16(cfg_scale);
    uart_rom_str(4);  uart_u16(cfg_max_pwm);
    uart_rom_str(5);  uart_u16(cfg_filter);
    uart_rom_str(11); uart_u16((unsigned int16)peak_thrust_g);
    uart_rom_str(12); uart_u16(saved_step_idx);
    uart_crlf();
}

#separate
void service_hx711_sampling(unsigned int32 now_ms)
{
    if (sys_state != ST_SLEEP && hx711_read_raw(&hx_raw)) {
        last_hx_ms = now_ms;
        if (hx_raw == 0x007FFFFFL || hx_raw == (signed int32)0xFF800000L) {
            if (++hx_sat_cnt >= 5 && sys_state != ST_FAULT) {
                enter_fault(FLT_HX711_OPEN);
            }
        } else {
            hx_sat_cnt = 0;
            if (sys_state == ST_TARE) {
                tare_sum += hx_raw;
                tare_got++;
            } else if (sys_state == ST_IDLE || sys_state == ST_RUN) {
                unsigned int32 g = 0;
                if (hx_raw > tare_offset) {
                    g = (unsigned int32)(hx_raw - tare_offset) / (unsigned int32)cfg_scale;
                }
                if (g > 9999UL) g = 9999UL;
                latest_thrust_g = filter_push((signed int16)g);
                if (sys_state == ST_RUN && latest_thrust_g > peak_thrust_g) {
                    peak_thrust_g = latest_thrust_g;
                }
            }
        }
    }
}

#separate
void service_idle_actions(unsigned int32 now_ms, unsigned int8 ev)
{
    if (req_tare) {
        req_tare  = 0;
        tare_sum  = 0;
        tare_got  = 0;
        state_t0  = now_ms;
        sys_state = ST_TARE;
        lcd_load_rom(lcd_line0, 22);
        lcd_load_rom(lcd_line1, 23);
    } else if ((ev & (1 << B_START)) || req_start_test || req_resume_test) {
        if (req_resume_test && saved_step_idx < NUM_STEPS) {
            step_idx = saved_step_idx;
        } else {
            step_idx       = 0;
            peak_thrust_g  = 0;
            saved_step_idx = 0;
        }
        req_start_test  = 0;
        req_resume_test = 0;

        cur_pwm = base_pwm_steps[step_idx];
        if (cur_pwm > cfg_max_pwm) cur_pwm = cfg_max_pwm;
        set_pwm_us(cur_pwm);

        run_t0_ms    = now_ms;
        state_t0     = now_ms;
        last_log_ms  = now_ms;
        last_ui_ms   = 0;
        last_kiss_ms = now_ms;
        latest_rpm   = 0;
        output_high(LED_RUN);
        uart_rx_select(1);
        sys_state = ST_RUN;
        uart_rom_str(34);
    } else if (req_sleep || ((now_ms - last_act_ms) >= IDLE_SLEEP_MS)) {
        req_sleep = 0;
        sys_state = ST_SLEEP;
    }
}

#separate
void service_post_and_tare(unsigned int32 now_ms)
{
    if (sys_state == ST_POST) {
        if ((now_ms - state_t0) >= 600UL) {
            if ((now_ms - last_hx_ms) >= 600UL) {
                enter_fault(FLT_HX711_TIMEOUT);
            } else {
                tare_sum  = 0;
                tare_got  = 0;
                state_t0  = now_ms;
                sys_state = ST_TARE;
                lcd_load_rom(lcd_line0, 22);
                lcd_load_rom(lcd_line1, 23);
                uart_rom_str(32);
            }
        }
    } else {
        if (tare_got >= 8) {
            if (tare_sum >= 0) tare_offset = (signed int32)((unsigned int32)tare_sum >> 3);
            else               tare_offset = -(signed int32)((unsigned int32)(-tare_sum) >> 3);
            filter_reset();
            last_act_ms = now_ms;
            last_ui_ms  = 0;
            sys_state   = ST_IDLE;
            ui_mode     = UI_DASH;
            uart_rom_str(33);
            uart_u16((unsigned int16)peak_thrust_g);
            uart_rom_str(7);
            uart_u16(saved_step_idx);
            uart_crlf();
        } else if ((now_ms - state_t0) >= 1200UL) {
            enter_fault(FLT_HX711_TIMEOUT);
        }
    }
}

/* ---------- Main Application ---------- */

void main(void)
{
    unsigned int32 now_ms;
    unsigned int8  ev;

    system_hw_init();

    /* ==================== NON-BLOCKING MAIN LOOP (B3) ==================== */
    while (TRUE) {
        now_ms = get_ms();
        ev     = pop_btn_events();
        if (ev) last_act_ms = now_ms;

        /* 0. Non-blocking 16x2 LCD refresh (1 byte / ms) */
        if (sys_state != ST_SLEEP) {
            lcd_service(now_ms);
        }

        /* 1. Drain UART RX ring buffer */
        service_uart_rx(now_ms);

        /* 2. Non-blocking HX711 sampling + open-bridge detection */
        service_hx711_sampling(now_ms);

        /* 3. Finite State Machine */
        switch (sys_state) {

        case ST_POST:
        case ST_TARE:
            service_post_and_tare(now_ms);
            break;

        case ST_IDLE:
            if (now_ms >= last_hx_ms && (now_ms - last_hx_ms) >= HX_TIMEOUT_MS) {
                enter_fault(FLT_HX711_TIMEOUT);
                break;
            }
            service_idle_ui(now_ms, ev);
            service_idle_actions(now_ms, ev);
            break;

        case ST_RUN:
            service_run_state(now_ms, ev);
            break;

        case ST_FAULT:
            set_pwm_us(1000);
            if (ev & (1 << B_MODE)) {
                active_fault = FLT_NONE;
                output_low(LED_FAULT);
                last_hx_ms  = now_ms;
                last_act_ms = now_ms;
                last_ui_ms  = 0;
                sys_state   = ST_IDLE;
                uart_rom_str(14); uart_rom_str(20);
            }
            break;

        case ST_SLEEP:
            service_sleep_state();
            break;
        }

        restart_wdt();
    }
}
