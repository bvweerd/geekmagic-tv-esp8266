#ifndef CONFIG_H
#define CONFIG_H

// Pin definitions
#define PIN_BACKLIGHT 5
#define PIN_BUTTON 4

// Display settings
#define DISPLAY_WIDTH 240
#define DISPLAY_HEIGHT 240

// WiFi settings
#define WIFI_AP_NAME "SmartClock-Setup"
// AP password is auto-generated (8-digit numeric) at runtime
#define WIFI_TIMEOUT 180
#define WIFI_RETRY_ATTEMPTS 5
#define WIFI_RETRY_DELAY_MS 2000
#define WIFI_CONNECTION_TIMEOUT 30000  // 30 seconds per attempt
#define WIFI_MONITOR_INTERVAL 60000    // Check WiFi every 60 seconds
#define WIFI_RECONNECT_INTERVAL 300000 // Try to reconnect every 5 minutes in AP mode

// mDNS settings
#define MDNS_HOSTNAME "smartclock"

// OTA settings
#define OTA_HOSTNAME "smartclock"
#ifndef OTA_PASSWORD // Set your own with a build flag, see CONTRIBUTING.md
#define OTA_PASSWORD "admin"
#endif

// Time
#define NTP_SERVER "pool.ntp.org"
#define GMT_OFFSET_MIN -43200 // Seconds
#define GMT_OFFSET_MAX 50400

// Web server
#define WEB_SERVER_PORT 80

// Update intervals
#define DISPLAY_UPDATE_INTERVAL 1000

// Button settings
#define BUTTON_DEBOUNCE_MS 50
#define BUTTON_SHORT_PRESS_MAX_MS 800
#define BUTTON_LONG_PRESS_MIN_MS 2000

// Filesystem
#define IMAGE_DIR "/image/"

// Highest theme number that is accepted (only stored, for the GeekMagic integration)
#define THEME_MAX 10

#endif
