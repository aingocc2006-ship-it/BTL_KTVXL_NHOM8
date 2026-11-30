#include <xc.h>

// Must match the number printed on crystal X1 (4000000, 8000000, 20000000...)
#define _XTAL_FREQ 8000000

#pragma config FOSC = HS
#pragma config WDTE = OFF
#pragma config PWRTE = ON       // power-up timer: gives LCD/VDD time to settle
#pragma config BOREN = OFF
#pragma config LVP = OFF
#pragma config CPD = OFF
#pragma config WRT = OFF
#pragma config DEBUG = OFF
#pragma config CP = OFF

// ---------------- Pin map (matches the real PCB) ----------------
// LCD: RS=RD1, RW=RD2, E=RD3, D4..D7=RD4..RD7 (4-bit mode)
#define LCD_RS      RD1
#define LCD_RW      RD2
#define LCD_E       RD3
#define LED         RB0         // RB0 (pin 33) -> R2 -> LED D2
#define COI         RB1         // RB1 (pin 34) -> R3 -> Q1 -> BUZ1
#define NGUONG      350         // threshold 35.0 C (unit 0.1 C)

// Timer0 overflows needed for ~0.5 s: (Fosc/4)/256/256 per second
#define SO_LAN_TRAN ((unsigned char)((_XTAL_FREQ / 4UL / 256UL / 256UL) / 2UL + 1))

volatile unsigned char co_doc = 1;   // =1: time to read temperature (set by Timer0)
volatile unsigned char dem = 0;      // Timer0 overflow counter

// ---------------- Interrupt ----------------
void __interrupt() isr(void)
{
    if (T0IF)
    {
        T0IF = 0;
        dem++;
        if (dem >= SO_LAN_TRAN)
        {
            dem = 0;
            co_doc = 1;
        }
    }
}

// ---------------- LCD 4-bit on PORTD ----------------
void lcd_nibble(unsigned char n)
{
    // keep low nibble (RS/RW/E), put data on RD4..RD7
    PORTD = (unsigned char)((PORTD & 0x0F) | ((n & 0x0F) << 4));
    LCD_E = 1;
    __delay_us(50);
    LCD_E = 0;
    __delay_us(50);
}

void lcd_cmd(unsigned char c)
{
    LCD_RS = 0;
    lcd_nibble(c >> 4);
    lcd_nibble(c & 0x0F);
    __delay_ms(2);
}

void lcd_data(unsigned char d)
{
    LCD_RS = 1;
    lcd_nibble(d >> 4);
    lcd_nibble(d & 0x0F);
    __delay_us(100);
}

void lcd_str(const char *s)
{
    while (*s)
    {
        lcd_data(*s++);
    }
}

void lcd_init(void)
{
    LCD_RW = 0;             // write mode only (RW is wired to RD2, not GND)
    LCD_E = 0;
    LCD_RS = 0;
    __delay_ms(100);        // real LCD needs time after power-up

    lcd_nibble(0x03);
    __delay_ms(5);
    lcd_nibble(0x03);
    __delay_ms(1);
    lcd_nibble(0x03);
    __delay_ms(1);
    lcd_nibble(0x02);       // switch to 4-bit mode
    __delay_ms(1);

    lcd_cmd(0x28);          // 4-bit, 2 lines, 5x8
    lcd_cmd(0x0C);          // display on, cursor off
    lcd_cmd(0x06);          // auto increment cursor
    lcd_cmd(0x01);          // clear display
    __delay_ms(2);
}

void lcd_goto(unsigned char dong, unsigned char cot)
{
    lcd_cmd((unsigned char)((dong == 1 ? 0x80 : 0xC0) + cot));
}

// ---------------- ADC ----------------
unsigned int doc_adc(void)
{
    __delay_us(25);
    GO_nDONE = 1;
    while (GO_nDONE);
    return ((unsigned int)ADRESH << 8) | ADRESL;
}

// ---------------- Main logic ----------------
void canh_bao(void)
{
    unsigned int adc;
    unsigned int nhiet = 0;             // temperature x10 (e.g. 355 = 35.5 C)
    unsigned char trang_thai;           // 0: normal, 1: alarm
    unsigned char trang_thai_cu = 255;

    TRISA = 0x01;           // RA0 input (LM35)
    TRISB = 0x00;           // PORTB output (LED, buzzer)
    TRISD = 0x00;           // PORTD output (LCD)

    PORTB = 0x00;
    PORTD = 0x00;

    ADCON1 = 0x8E;          // right justified, only AN0 analog
    ADCON0 = 0x81;          // Fosc/32 (Tad = 4 us at 8 MHz), channel AN0, ADC on

    // RBPU=1 (pull-ups off), T0CS=0, PSA=0, prescaler 1:256
    OPTION_REG = 0x87;

    INTCON = 0xA0;          // GIE=1, T0IE=1

    lcd_init();
    lcd_goto(1, 0);
    lcd_str("Nhiet do:");

    while (1)
    {
        if (co_doc)
        {
            co_doc = 0;

            adc = doc_adc();

            // LM35: 10 mV/C, Vref = 5 V, 10-bit ADC -> T(x10) = adc * 5000 / 1023
            nhiet = (unsigned int)(((unsigned long)adc * 5000UL) / 1023UL);

            // Show "xx.x C"
            lcd_goto(1, 10);
            lcd_data((unsigned char)((nhiet / 100) % 10 + '0'));
            lcd_data((unsigned char)((nhiet / 10) % 10 + '0'));
            lcd_data('.');
            lcd_data((unsigned char)(nhiet % 10 + '0'));
            lcd_data(' ');
            lcd_data('C');
        }

        trang_thai = (nhiet >= NGUONG) ? 1 : 0;

        // Update LED, buzzer and line 2 only when state changes
        if (trang_thai != trang_thai_cu)
        {
            trang_thai_cu = trang_thai;

            LED = trang_thai;
            COI = trang_thai;

            lcd_goto(2, 0);
            if (trang_thai == 1)
            {
                lcd_str("CANH BAO!!!     ");
            }
            else
            {
                lcd_str("Binh thuong     ");
            }
        }
    }
}

void main(void)
{
    canh_bao();
}