/*
 * Virtual AM32 / KISS ESC Simulator for Proteus 8 VSM (MKT-308 Thrust Stand)
 * MCU      : PIC16F628A @ 20 MHz HS Crystal (U4 in Proteus Schematic)
 * Function :
 *  - Measures 50 Hz servo PWM pulse width (1000..2000 us) on RB0/INT from PIC16F887 RC2/CCP1
 *  - Transmits 10-byte CRC-8 KISS ESC telemetry packets at 115200 8N1 on RB2/TX every 40 ms
 *  - RA0 active-LOW Over-Temp Fault Test input (SW_OVERTEMP -> 92 C to test Fault E-03)
 */

#include <16F628A.h>
#fuses HS, NOWDT, PUT, NOMCLR, NOPROTECT, NOLVP, BROWNOUT
#use delay(crystal=20000000)
#use rs232(baud=115200, xmit=PIN_B2, rcv=PIN_B1, bits=8, parity=N, stop=1)

#define PIN_PWM_IN    PIN_B0
#define PIN_OVERTEMP  PIN_A0

volatile unsigned int16 t_rise      = 0;
volatile unsigned int16 meas_ticks  = 1250; // 1000 us * 1.25 ticks/us
volatile int1           edge_rising = 1;
volatile unsigned int8  pulse_age   = 0;

#INT_EXT
void ext_isr(void)
{
    unsigned int16 now = get_timer1();
    if (edge_rising) {
        t_rise = now;
        ext_int_edge(H_TO_L);
        edge_rising = 0;
    } else {
        unsigned int16 dt = now - t_rise;
        if (dt >= 1000 && dt <= 3000) {
            meas_ticks = dt;
            pulse_age  = 0;
        }
        ext_int_edge(L_TO_H);
        edge_rising = 1;
    }
}

unsigned int8 kiss_crc8(unsigned int8 *buf, unsigned int8 len)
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

void main(void)
{
    unsigned int8  pkt[10];
    unsigned int16 ticks, pwm_us, volt_cv, curr_ca, mah_used, erpm_100;
    unsigned int32 rpm;
    unsigned int8  temp_c, i;

    setup_comparator(NC_NC_NC_NC);
    setup_timer_1(T1_INTERNAL | T1_DIV_BY_4); // 0.8 us/tick @ 20 MHz
    set_timer1(0);

    ext_int_edge(L_TO_H);
    edge_rising = 1;
    enable_interrupts(INT_EXT);
    enable_interrupts(GLOBAL);

    mah_used = 15;

    while (TRUE) {
        delay_ms(40); // 25 Hz KISS telemetry frame rate

        disable_interrupts(GLOBAL);
        ticks = meas_ticks;
        if (pulse_age < 250) pulse_age++;
        enable_interrupts(GLOBAL);

        pwm_us = (unsigned int16)(((unsigned int32)ticks * 4UL) / 5UL);
        if (pulse_age > 5 || pwm_us < 1000) pwm_us = 1000;
        if (pwm_us > 2000) pwm_us = 2000;

        /* Temperature: 32..56 C normal, 92 C when SW_OVERTEMP (RA0) closed to GND */
        if (!input(PIN_OVERTEMP)) {
            temp_c = 92;
        } else {
            temp_c = (unsigned int8)(32 + ((pwm_us > 1000) ? ((pwm_us - 1000) / 25) : 0));
        }

        /* 4S LiPo voltage sag under load: 16.40 V idle -> ~14.80 V under load */
        volt_cv = (unsigned int16)(1640 - ((pwm_us > 1000) ? ((pwm_us - 1000) / 4) : 0));

        if (pwm_us > 1025) {
            curr_ca  = (unsigned int16)((pwm_us - 1000) * 3);     // 0.01 A units
            rpm      = (unsigned int32)(pwm_us - 1000) * 13UL;    // 1100->1300 .. 1600->7800 RPM
            erpm_100 = (unsigned int16)((rpm * 7UL) / 100UL);     // 14-pole motor (7 pole-pairs)
            if ((mah_used < 60000) && (pwm_us > 1200)) mah_used++;
        } else {
            curr_ca  = 0;
            erpm_100 = 0;
        }

        pkt[0] = temp_c;
        pkt[1] = make8(volt_cv, 1);
        pkt[2] = make8(volt_cv, 0);
        pkt[3] = make8(curr_ca, 1);
        pkt[4] = make8(curr_ca, 0);
        pkt[5] = make8(mah_used, 1);
        pkt[6] = make8(mah_used, 0);
        pkt[7] = make8(erpm_100, 1);
        pkt[8] = make8(erpm_100, 0);
        pkt[9] = kiss_crc8(pkt, 9);

        for (i = 0; i < 10; i++) {
            putc(pkt[i]);
        }
    }
}
