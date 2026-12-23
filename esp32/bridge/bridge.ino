// Wi-Fi bridge: takes a signed app from the PC over Wi-Fi and gives it to the
// Nucleo's bootloader over UART. The Nucleo checks the signature, not the ESP32.
//
// Two FreeRTOS tasks run at the same time:
//   loop()         talks to the PC over Wi-Fi
//   nucleo_task()  talks to the bootloader over UART
// They only share two queues. "pieces" carries the app to the Nucleo, "messages"
// carries text back to the PC. When pieces is full, loop() stops reading from
// Wi-Fi, so a big app never has to fit in memory.
//
// packet.c/.h and crc32.c/.h are copies of the ones in common/. Arduino only
// builds files that are in this folder. "make test" checks that they're the same.
#include <WiFi.h>
#include "secrets.h"
extern "C" {
#include "packet.h"
}

#define PIN_FROM_NUCLEO  16     // to D8 on the Nucleo
#define PIN_TO_NUCLEO    17     // to D2
#define PIN_RESET        18     // to RESET
#define TCP_PORT         3333
#define GONE             0xFFFF // piece length that means the PC disconnected

// Same numbers as common/update.h
enum { CMD_HELLO = 1, CMD_BEGIN, CMD_DATA, CMD_END, CMD_BOOT };
enum { ACK = 0x10, ERR_PACKET = 1 };

struct piece {
    uint16_t len;               // 0 = that was everything
    uint8_t data[256];
};

struct message {
    bool last;
    char text[80];
};

static QueueHandle_t pieces, messages;
static TaskHandle_t nucleo;
static WiFiServer server(TCP_PORT);

// ---- The Nucleo side ----

static struct packet answer;

static void say(bool last, const char *format, ...)
{
    struct message m;
    va_list args;

    m.last = last;
    va_start(args, format);
    vsnprintf(m.text, sizeof(m.text), format, args);
    va_end(args);
    xQueueSend(messages, &m, portMAX_DELAY);
}

// Pulls the reset pin low for a moment, like pressing the black button. The rest
// of the time the pin is an input, so the button and the ST-LINK still work.
static void reset_nucleo()
{
    pinMode(PIN_RESET, OUTPUT);
    digitalWrite(PIN_RESET, LOW);
    delay(10);
    pinMode(PIN_RESET, INPUT);
}

// Sends one packet and waits for the answer. Tries again if it gets lost.
// Returns 0 for ACK, the reason for a NAK, or -1 for no answer.
static int command(uint8_t type, const void *data, uint16_t len, uint32_t timeout, int tries)
{
    static uint8_t out[PACKET_MAX_SIZE];
    static struct packet_reader reader;
    uint32_t size = packet_build(out, type, data, len);

    while (tries-- > 0) {
        while (Serial2.available())
            Serial2.read();             // throw away old bytes
        reader.count = 0;
        Serial2.write(out, size);

        uint32_t start = millis();
        int result = 0;
        while (result == 0 && millis() - start < timeout) {
            if (Serial2.available())
                result = packet_read(&reader, Serial2.read(), &answer);
            else
                vTaskDelay(1);          // let other tasks run
        }
        if (result == 1 && answer.type == ACK)
            return 0;
        if (result == 1 && answer.data[0] != ERR_PACKET)
            return answer.data[0];
    }
    return -1;
}

// Passes on what the new app prints, until it's confirmed or the old one is back.
static void watch_app()
{
    char line[64];
    unsigned n = 0;
    uint32_t start = millis();

    while (millis() - start < 60000) {
        if (!Serial2.available()) {
            vTaskDelay(1);
            continue;
        }
        char c = Serial2.read();
        if (c != '\n') {
            if (c >= ' ' && c <= '~' && n < sizeof(line) - 1)
                line[n++] = c;
            continue;
        }
        line[n] = 0;
        n = 0;
        say(false, "app %s", line);
        if (strcmp(line, "confirmed") == 0) {
            say(true, "confirmed");
            return;
        }
        if (strncmp(line, "app version", 11) == 0 && !strstr(line, "on trial")) {
            say(true, "rolled back");
            return;
        }
    }
    say(true, "silent");
}

// One whole update. Returns false if it stopped early.
static bool update()
{
    static struct piece p;
    static uint8_t data[PACKET_MAX_DATA];
    uint32_t info[2], offset = 0;
    int err;

    reset_nucleo();
    if (command(CMD_HELLO, 0, 0, 100, 10) != 0) {
        say(true, "no nucleo");
        return false;
    }
    memcpy(info, answer.data, sizeof(info));
    say(false, "slot %u %u", (unsigned)info[1], (unsigned)info[0]);

    // The first piece is the header, the rest is the app.
    for (bool first = true; ; first = false) {
        if (!xQueueReceive(pieces, &p, pdMS_TO_TICKS(5000)) || p.len == GONE) {
            say(true, "wifi stopped");
            return false;
        }
        if (p.len == 0 && first) {
            say(true, "only checking");
            return false;
        }
        if (p.len == 0)
            break;

        if (first) {
            err = command(CMD_BEGIN, p.data, p.len, 10000, 5);
        } else {
            memcpy(data, &offset, 4);
            memcpy(&data[4], p.data, p.len);
            err = command(CMD_DATA, data, p.len + 4, 500, 5);
            offset += p.len;
        }
        if (err != 0) {
            say(true, "error %d", err);
            return false;
        }
        say(false, "sent %u", (unsigned)offset);
    }

    err = command(CMD_END, 0, 0, 10000, 5);
    if (err != 0) {
        say(true, "error %d", err);
        return false;
    }
    say(false, "accepted");
    command(CMD_BOOT, 0, 0, 100, 1);
    return true;
}

static void nucleo_task(void *)
{
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);    // sleep until a PC connects
        if (update())
            watch_app();
        else
            reset_nucleo();                         // back to the old app
    }
}

// ---- The Wi-Fi side ----

void setup()
{
    pinMode(PIN_RESET, INPUT);
    Serial.begin(115200);
    Serial2.begin(115200, SERIAL_8N1, PIN_FROM_NUCLEO, PIN_TO_NUCLEO);

    pieces = xQueueCreate(16, sizeof(struct piece));
    messages = xQueueCreate(16, sizeof(struct message));
    xTaskCreate(nucleo_task, "nucleo", 4096, NULL, 1, &nucleo);

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_NAME, WIFI_PASSWORD);
    Serial.print("\nconnecting to Wi-Fi");
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }
    WiFi.setSleep(false);       // faster answers
    server.begin();
    Serial.print("\nconnected, my address is ");
    Serial.println(WiFi.localIP());
}

// Arduino runs loop() over and over in its own task.
void loop()
{
    static struct piece p;
    struct message m;
    uint32_t got = 0;           // bytes of p so far
    bool open = true;

    WiFiClient pc = server.accept();
    if (!pc) {
        delay(20);
        return;
    }
    Serial.println("PC connected");
    xQueueReset(pieces);
    xTaskNotifyGive(nucleo);

    // Go back and forth between the two queues, and never wait long on one.
    while (true) {
        if (xQueueReceive(messages, &m, 1)) {
            pc.println(m.text);
            Serial.println(m.text);
            if (m.last)
                break;
        }
        if (!open)
            continue;

        // A piece comes in as its length (2 bytes) and then the data.
        uint32_t need = got < 2 ? 2 : 2 + p.len;
        if (got < need) {
            if (pc.available() > 0) {
                int n = pc.read((uint8_t *)&p + got, need - got);
                if (n > 0)
                    got += n;
                if (got == 2 && p.len > sizeof(p.data))
                    p.len = GONE;       // not our script
            } else if (!pc.connected()) {
                p.len = GONE;
            }
        }
        if (p.len == GONE) {
            open = !xQueueSend(pieces, &p, 0);
        } else if (got >= 2 && got == 2u + p.len) {
            if (xQueueSend(pieces, &p, 0))
                got = 0;
        }
    }
    p.len = 0;
    delay(100);                 // let the last message get out
    pc.stop();
}
