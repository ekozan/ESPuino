// clang-format off

#ifndef __ESPUINO_SETTINGS_CUSTOM_H__
#define __ESPUINO_SETTINGS_CUSTOM_H__
    #include "Arduino.h"

    //######################### INFOS ####################################
    /* RFID music box: ESP32-S3-WROOM-1 N16R8 (DevKitC-1 clone).
    PCM5102 + PAM8403, RC522 on SPI, 3.3 V microSD on SPI (separate HSPI bus),
    3 active-low buttons + KY-040 rotary encoder, LiFePO4 measured via a 100k/100k divider on GPIO1.
    Avoid: 0, 3, 45, 46 (strapping), 35-37 (octal PSRAM), 43/44 (UART), 48 (RGB LED).
    */

    //################## GPIO-configuration ##############################
    // Please note: GPIOs 34, 35, 36, 39 are input-only and don't have pullup-resistors.
    // So if connecting a button to these, make sure to add a 10k-pullup-resistor for each button.
    // Further infos: https://randomnerdtutorials.com/esp32-pinout-reference-gpios/
    #ifdef SD_MMC_1BIT_MODE
        // uSD-card-reader (via SD-MMC 1Bit)
        //
        // SD_MMC uses fixed pins
        //  (MOSI)    15  CMD
        //  (SCK)     14  SCK
        //  (MISO)     2  D0
    #else
        // uSD-card-reader (via SPI)
        #define SD_SPI_FREQUENCY            20000000    // 20 MHz (falls back to 4 MHz if the card does not mount)
        #define SPISD_CS                    39          // GPIO for chip select (SD)
        #ifndef SINGLE_SPI_ENABLE
            #define SPISD_MOSI              41          // GPIO for master out slave in (SD) => not necessary for single-SPI
            #define SPISD_MISO              42          // GPIO for master in slave ou (SD) => not necessary for single-SPI
            #define SPISD_SCK               40          // GPIO for clock-signal (SD) => not necessary for single-SPI
        #endif
    #endif

    // RFID (via SPI)
    #define RST_PIN                         99          // RC522 RST is tied to 3.3 V
    #define RFID_CS                         10          // GPIO for chip select (RFID)
    #define RFID_MOSI                       11          // GPIO for master out slave in (RFID)
    #define RFID_MISO                       13          // GPIO for master in slave out (RFID)
    #define RFID_SCK                        12          // GPIO for clock-signal (RFID)

    #if defined(RFID_READER_TYPE_RUNTIME) 
        #define RFID_BUSY                   47          // PN5180 BUSY PIN (not wired with the RC522)
        #define RFID_RST                    38          // PN5180 RESET PIN (not wired with the RC522)
        #define RFID_IRQ                    99          // PN5180 IRQ PIN (only needed for low power card detection)
    #endif
    // I2S (DAC)
    #define I2S_DOUT                        6           // Digital out (I2S)
    #define I2S_BCLK                        4           // BCLK (I2S)
    #define I2S_LRC                         5           // LRC (I2S)

    // Rotary encoder
    #ifdef USEROTARY_ENABLE
        //#define REVERSE_ROTARY                        // To reverse encoder's direction; switching CLK / DT in hardware does the same
        #define ROTARYENCODER_CLK           7           // rotary encoder's CLK (KY-040 powered from 3.3 V)
        #define ROTARYENCODER_DT            8           // rotary encoder's DT
    #endif

    // Amp enable (optional)
    #define GPIO_PA_EN                      17          // Amp power switch: 2N7002 (gate 100 kOhm to GND) driving the AO3401 that feeds the PAM8403
    //#define GPIO_HP_EN                      113         // To enable amp for headphones (GPIO or port-channel)

    // Control-buttons (set to 99 to DISABLE; 0->39 for GPIO; 100->115 for port-expander)
    #define NEXT_BUTTON                     15          // Button 0: GPIO to detect next
    #define PREVIOUS_BUTTON                 16          // Button 1: GPIO to detect previous (Important: as of 19.11.2020 changed from 33 to 2; make sure to change in SD-MMC-mode)
    #define PAUSEPLAY_BUTTON                18          // Button 2: GPIO to detect pause/play (via D4 1N5817, cathode on the button side)
    #define ROTARYENCODER_BUTTON             9          // (set to 99 to disable; 0->39 for GPIO; 100->115 for port-expander)
    #define BUTTON_4                        99          // Button 4: unnamed optional button
    #define BUTTON_5                        99          // Button 5: unnamed optional button

    //#define BUTTONS_LED                   114         // Powers the LEDs of the buttons. Make sure the current consumed by the LEDs can be handled by the used GPIO

    // Channels of port-expander can be read cyclic or interrupt-driven. It's strongly recommended to use the interrupt-way!
    // Infos: https://forum.espuino.de/t/einsatz-des-port-expanders-pca9555/306
    #ifdef PORT_EXPANDER_ENABLE
        #define PE_INTERRUPT_PIN            99          // GPIO that is used to receive interrupts from port-expander
    #endif

    // I2C-configuration (necessary for RC522 [only via i2c - not spi!] or port-expander)
    #ifdef I2C_2_ENABLE
        #define ext_IIC_CLK                 14          // i2c-SCL (clock); nothing connected. Not 18: that is the Play button
        #define ext_IIC_DATA                21          // i2c-SDA (data)
    #endif

    // Wake-up button => this also is the interrupt-pin if port-expander is enabled!
    // Please note: only RTC-GPIOs (0, 4, 12, 13, 14, 15, 25, 26, 27, 32, 33, 34, 35, 36, 39, 99) can be used! Set to 99 to DISABLE.
    // Please note #2: this button can be used as interrupt-pin for port-expander. If so, all pins connected to port-expander can wake up ESPuino.
    #define WAKEUP_BUTTON                   PAUSEPLAY_BUTTON // Defines the button that is used to wake up ESPuino from deepsleep.

    // (optional) Power-control
    // Power latch: the Play button pulls the gate of Q1 (AO3401) low, which enables the TPS63020.
    // The ESP then keeps it on by driving POWER HIGH (2N7002 Q2 holds the gate low) and releases it to
    // switch the whole box off. Deep sleep is only a fallback (FORCE jumper fitted).
    #define POWER                           48          // HIGH = keep the TPS63020 enabled
    #define POWER_LATCH

    // (optional) Neopixel
    //#define LED_PIN                       12          // GPIO for Neopixel-signaling

    // (optinal) Headphone-detection
    #ifdef HEADPHONE_ADJUST_ENABLE
        //#define DETECT_HP_ON_HIGH                       // Per default headphones are supposed to be connected if HT_DETECT is LOW. DETECT_HP_ON_HIGH will change this behaviour to HIGH.
        #define HP_DETECT                   22          // GPIO that detects, if there's a plug in the headphone jack or not
    #endif

	// (optional) Monitoring of battery-voltage via ADC
	#ifdef MEASURE_BATTERY_VOLTAGE
		#define VOLTAGE_READ_PIN	1 		        // GPIO used to monitor battery-voltage.
		constexpr float s_offsetVoltage = 0.00;		// DEFAULT ONLY - the correction is configured in the web UI (General -> Battery) and stored in NVS. This value is just the first-boot seed / fallback.
		constexpr uint16_t rdiv1 = 100;			    // Rdiv1 of voltage-divider (kOhms)
		constexpr uint16_t rdiv2 = 100;			    // Rdiv2 of voltage-divider (kOhms) => used to measure voltage via ADC!
		constexpr adc_attenuation_t inputAttenuation = ADC_11db;		// ADC_0db (0.1->0.95V) // ADC_2_5db (0.1->1.25V) // ADC_6db (0.15->1.75V) // ADC_11db (0.14->2.45V)
	#endif

    // (optional) hallsensor. Make sure the GPIO defined doesn't overlap with existing configuration. Please note: only user-support is provided for this feature.
    #ifdef HALLEFFECT_SENSOR_ENABLE
        #define HallEffectSensor_PIN        34  	// GPIO that is used for hallsensor (ADC); user-support: https://forum.espuino.de/t/magnetische-hockey-tags/1449/35
    #endif

    // (Optional) remote control via infrared
    #ifdef IR_CONTROL_ENABLE
        #define IRLED_PIN                   22              // GPIO where IR-receiver is connected (only tested with VS1838B)
        #define IR_DEBOUNCE                 200             // Interval in ms to wait at least for next signal (not used for actions volume up/down)

        // Actions available. Use your own remote control and have a look at the console for "Command=0x??". E.g. "Protocol=NEC Address=0x17F Command=0x68 Repeat gap=39750us"
        // Make sure to define a hex-code not more than once as this will lead to a compile-error
        // https://forum.espuino.de/t/neues-feature-fernsteuerung-per-infrarot-fernbedienung/265
        #define RC_PLAY                     0x68            // command for play
        #define RC_PAUSE                    0x67            // command for pause
        #define RC_NEXT                     0x6b            // command for next track of playlist
        #define RC_PREVIOUS                 0x6a            // command for previous track of playlist
        #define RC_FIRST                    0x6c            // command for first track of playlist
        #define RC_LAST                     0x6d            // command for last track of playlist
        #define RC_VOL_UP                   0x1a            // Command for volume up (one step)
        #define RC_VOL_DOWN                 0x1b            // Command for volume down (one step)
        #define RC_MUTE                     0x1c            // Command to mute ESPuino
        #define RC_SHUTDOWN                 0x2a            // Command for deepsleep
        #define RC_BLUETOOTH                0x72            // Command to enable/disable bluetooth
        #define RC_FTP                      0x65            // Command to enable FTP-server
    #endif
#endif
