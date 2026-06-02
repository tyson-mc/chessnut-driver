#include <stdio.h>
#include <stdlib.h>

#include "EasyLink.h"
#include "easy_link_c.h"

enum {
  kRecommendedSdkVersionLength = 20,
  kRecommendedMcuVersionLength = 100,
  kRecommendedBleVersionLength = 100
};

/* Returns 1 on success, 0 on failure */
static int connect_to_chessboard(void) {
  printf("[DEBUG] Connecting to chessboard via HID ...\n");
  if (cl_connect() == 1) {
    printf("Successfully connected to chessboard\n");
    return 1;
  }
  fprintf(stderr, "[ERROR] Failed to connect to chessboard.  Exiting ...\n");
  return 0;
}

static void print_battery_level(void) {
  const int level = cl_get_battery();
  if (level >= 0)
    printf("Battery level: %d%%\n", level);
  else
    fprintf(stderr, "[ERROR] Could not query the battery level\n");
}

static void print_sdk_version(void) {
  char sdk_version[kRecommendedSdkVersionLength];
  const size_t len = cl_version(sdk_version);
  if (len > 0)
    printf("[DEBUG] SDK version: %.*s\n", (int)len, sdk_version);
  else
    fprintf(stderr, "[ERROR] Could not get SDK version\n");
}

static void print_mcu_version(void) {
  char mcu_version[kRecommendedMcuVersionLength];
  const size_t len = cl_get_mcu_version(mcu_version);
  if (len > 0)
    printf("MCU hardware version: %.*s\n", (int)len, mcu_version);
  else
    fprintf(stderr, "[ERROR] Could not query MCU hardware version\n");
}

static void print_ble_version(void) {
  char ble_version[kRecommendedBleVersionLength];
  const size_t len = cl_get_ble_version(ble_version);
  if (len > 0)
    printf("BLE hardware version: %.*s\n", (int)len, ble_version);
  else
    fprintf(stderr, "[ERROR] Could not query BLE hardware version\n");
}

static void print_welcome_message(void) {

}

static void enable_d5_e4_leds(void) {
  printf("Enabling LEDs for squares d5 and e4\n");
  const char *leds[8] = 
     {"00000000", 
      "00000000", 
      "00000000", 
      "00010000",
      "00001000",
      "00000000",
      "00000000",
      "00000000"};
  if (cl_led(leds) == 0)
    fprintf(stderr, "[ERROR] Could not enable/disable LEDs\n");
}

static void print_file_count(void) {
  const int count = cl_get_file_count();
  if (count >= 0)
    printf("Stored game files: %d\n", count);
  else
    fprintf(stderr, "[ERROR] Could not retrieve number of stored game files\n");
}

int main(void) {
  print_sdk_version();

  if (!connect_to_chessboard()) return EXIT_FAILURE;

  print_mcu_version();
  print_ble_version();
  print_battery_level();
  print_welcome_message();


  enable_d5_e4_leds();
  print_file_count();

  printf("[DEBUG] Disconnecting from chessboard\n");
  cl_disconnect();
  getchar();
  return EXIT_SUCCESS;
}
