/*
 * See documentation at https://nRF24.github.io/RF24
 * See License information at root directory of this library
 * Author: Brendan Doherty (2bndy5)
 *
 * Converted to ESP-IDF from the Arduino GettingStarted example.
 *
 * A simple example of sending data from 1 nRF24L01 transceiver to another.
 *
 * This example was written to be used on 2 devices acting as "nodes".
 * Use the serial monitor to change each node's behavior.
 */
#include <ctype.h>
#include <RF24.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include <driver/spi_master.h>
#include <driver/uart.h>

#ifdef RF24_CE_PIN
    #define CE_PIN RF24_CE_PIN
#else
    #define CE_PIN 16
#endif

#ifdef RF24_CSN_PIN
    #define CSN_PIN RF24_CSN_PIN
#else
    #define CSN_PIN 15
#endif

RF24 radio = RF24(CE_PIN, CSN_PIN);

static const char* TAG = "RF24/examples_esp/getting_started";

// Let these addresses be used for the pair
uint8_t address[][6] = { "1Node", "2Node" };
// It is very helpful to think of an address as a path instead of as
// an identifying device destination

// to use different addresses on a pair of radios, we need a variable to
// uniquely identify which address this radio will use to transmit
bool radioNumber = 1; // 0 uses address[0] to transmit, 1 uses address[1] to transmit

// Used to control whether this node is sending or receiving
bool role = false; // true = TX role, false = RX role

// For this example, we'll be using a payload containing
// a single float number that will be incremented
// on every successful transmission
float payload = 0.0;

/// @brief Read a single character from UART (non-blocking). Returns -1 if no data.
static int uart_read_char()
{
    uint8_t c;
    int len = uart_read_bytes(UART_NUM_0, &c, 1, 0);
    if (len > 0) {
        return (int)c;
    }
    return -1;
}

/// @brief Initialize UART0 for serial console input
static void uart_init()
{
    uart_config_t uart_config = {
        .baud_rate = 115200,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    uart_driver_install(UART_NUM_0, 256, 0, 0, NULL, 0);
    uart_param_config(UART_NUM_0, &uart_config);
}

extern "C" void app_main(void)
{
    // Initialize UART for serial input
    uart_init();

    // Initialize SPI bus
    SPIClass spi;
    spi.begin(SPI2_HOST);
    printf("SPI bus configured\n");
    printf("using CE_PIN pin %d!\n", CE_PIN);
    printf("using CSN_pin pin %d!\n", CSN_PIN);

    // initialize the transceiver on the SPI bus
    if (!radio.begin(&spi)) {
        printf("radio hardware is not responding!!\n");
        while (1) {
            vTaskDelay(1000 / portTICK_PERIOD_MS);
        }
    }

    // print example's introductory prompt
    printf("RF24/examples/GettingStarted\n");

    // To set the radioNumber via the Serial monitor on startup
    printf("Which radio is this? Enter '0' or '1'. Defaults to '0'\n");
    // wait for user input
    int input = -1;
    while (input < 0) {
        input = uart_read_char();
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
    radioNumber = (input == '1');
    printf("radioNumber = %d\n", (int)radioNumber);

    // role variable is hardcoded to RX behavior, inform the user of this
    printf("*** PRESS 'T' to begin transmitting to the other node\n");

    // Set the PA Level low to try preventing power supply related problems
    // because these examples are likely run with nodes in close proximity to
    // each other.
    radio.setPALevel(RF24_PA_LOW); // RF24_PA_MAX is default.

    // save on transmission time by setting the radio to only transmit the
    // number of bytes we need to transmit a float
    radio.setPayloadSize(sizeof(payload)); // float datatype occupies 4 bytes

    // set the TX address of the RX node for use on the TX pipe (pipe 0)
    radio.stopListening(address[radioNumber]); // put radio in TX mode

    // set the RX address of the TX node into a RX pipe
    radio.openReadingPipe(1, address[!radioNumber]); // using pipe 1

    // additional setup specific to the node's RX role
    if (!role) {
        radio.startListening(); // put radio in RX mode
    }

    // For debugging info
    // radio.printDetails();       // (smaller) function that prints raw register values
    // radio.printPrettyDetails(); // (larger) function that prints human readable data

    // main loop
    while (true) {

        if (role) {
            // This device is a TX node

            int64_t start_timer = esp_timer_get_time();                    // start the timer (microseconds)
            bool report = radio.write(&payload, sizeof(float));            // transmit & save the report
            int64_t end_timer = esp_timer_get_time();                      // end the timer

            if (report) {
                printf("Transmission successful! ");               // payload was delivered
                printf("Time to transmit = ");
                printf("%lld", (long long)(end_timer - start_timer));  // print the timer result
                printf(" us. Sent: ");
                printf("%f\n", payload);  // print payload sent
                payload += 0.01;          // increment float payload
            } else {
                printf("Transmission failed or timed out\n"); // payload was not delivered
            }

            // to make this example readable in the serial monitor
            vTaskDelay(1000 / portTICK_PERIOD_MS); // slow transmissions down by 1 second

        } else {
            // This device is a RX node

            uint8_t pipe;
            if (radio.available(&pipe)) {              // is there a payload? get the pipe number that received it
                uint8_t bytes = radio.getPayloadSize(); // get the size of the payload
                radio.read(&payload, bytes);             // fetch payload from FIFO
                printf("Received %d bytes on pipe %d: %f\n", bytes, pipe, payload);
            }
        } // role

        // check for serial input to change role
        int c = uart_read_char();
        if (c >= 0) {
            char ch = (char)toupper(c);
            if (ch == 'T' && !role) {
                // Become the TX node
                role = true;
                printf("*** CHANGING TO TRANSMIT ROLE -- PRESS 'R' TO SWITCH BACK\n");
                radio.stopListening();

            } else if (ch == 'R' && role) {
                // Become the RX node
                role = false;
                printf("*** CHANGING TO RECEIVE ROLE -- PRESS 'T' TO SWITCH BACK\n");
                radio.startListening();
            }
        }

        vTaskDelay(10 / portTICK_PERIOD_MS); // small yield to avoid watchdog
    } // main loop
}
