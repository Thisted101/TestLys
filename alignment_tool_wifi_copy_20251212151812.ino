#include <Bounce2.h>
#include "pwm.h"
#include "WiFiS3.h"
#include "arduino_secrets.h"

#define TRUE 1
#define FALSE 0

#define DEBUG TRUE
#define DEBUG_PWM FALSE
#define DEBUG_WEBSERVER TRUE

#define DEBOUNCE_INTERVAL 1

// Constants
const uint8_t gpio_driver_one_button_move_forth = 5;        // Push button driver one direction
const uint8_t gpio_driver_one_button_move_back = 4;         // Push button driver one for opposite direction
const uint8_t gpio_driver_one_direction = 6;                // DIR- driver one output pin
const uint8_t gpio_driver_one_enable = 7;                   // EN- driver one output pin

const uint8_t gpio_driver_two_button_move_forth = 8;        // Push button driver two direction
const uint8_t gpio_driver_two_button_move_back = 9;         // Push button driver two for opposite direction
const uint8_t gpio_driver_two_direction = 12;               // DIR- driver two output pin
const uint8_t gpio_driver_two_enable = 11;                  // EN- driver two output pin

const uint8_t gpio_drivers_pulse = 10;                      // PUL- drivers PWM output pin
const uint8_t gpio_drivers_pulse_int = 3;                   // PUL_INT- drivers PULSE INT input pin
const uint8_t gpio_speed_control = A0;                      // Potentiometer Analog input
const uint8_t gpio_home_left = 2;            // limit switch


const uint8_t gpio_adc_sensor = A1;
// Variables
bool driver_one_current_direction = LOW;                    // Driver One Current Direction
bool driver_two_current_direction = LOW;                    // Driver Two Current Direction

uint8_t driver_select = 0;                                  // Specifies which driver will turn on based on pressed button

PwmOut PWM_Instance(gpio_drivers_pulse);

float frequency = 0.0f;
float duty_cycle = 0.0;
float period = 0.0f;

bool is_pwm_suspended = true;

volatile uint16_t adc_sensor_value = 0;


// Debouncers
Bounce2::Button driver_one_button_move_forth = Bounce2::Button();
Bounce2::Button driver_one_button_move_back = Bounce2::Button();
Bounce2::Button driver_two_button_move_forth = Bounce2::Button();
Bounce2::Button driver_two_button_move_back = Bounce2::Button();

// WiFi
char ssid[] = SECRET_SSID;        // your network SSID (name)
char pass[] = SECRET_PASS;        // your network password (use for WPA, or use as key for WEP)
int status = WL_IDLE_STATUS;
WiFiServer server(80);

// Networking
bool status_request = false;
bool auto_request = false;
bool normal_request = false;
bool status_adc_request = false;
// Status
bool busy = false;
int steps_left = 0;
bool auto_calibrating = false;

enum Direction {
  up,
  down,
  left,
  right,
  none
};

Direction current_direction = none;

// Read buttons status
void read_buttons(void) {
    driver_one_button_move_forth.update();
    driver_one_button_move_back.update();
    driver_two_button_move_forth.update();
    driver_two_button_move_back.update();
}

void start_pwm_when_suspended() {
  period = (1/frequency)*1000000.0f;
  duty_cycle = 50.0f;

  if (is_pwm_suspended) {
    is_pwm_suspended = false;
    PWM_Instance.resume();
  }
}

void print_current_net() {
  // print the SSID of the network you're attached to:
  Serial.print("SSID: ");
  Serial.println(WiFi.SSID());

  // print the MAC address of the router you're attached to:
  byte bssid[6];
  WiFi.BSSID(bssid);
  Serial.print("BSSID: ");
  Serial.println();
  IPAddress ip = WiFi.localIP();
  Serial.print("IP Address:");
  Serial.println(ip);
  Serial.println();
  print_mac_address(bssid);

  // print the received signal strength:
  long rssi = WiFi.RSSI();
  Serial.print("Signal strength (RSSI):");
  Serial.println(rssi);

  // print the encryption type:
  byte encryption = WiFi.encryptionType();
  Serial.print("Encryption Type:");
  Serial.println(encryption, HEX);
  Serial.println();

  Serial.print("To see this page in action, open a browser to http://");
  Serial.println(ip);
  Serial.println();
}

void print_mac_address(byte mac[]) {
  for (int i = 0; i < 6; i++) {
    if (i > 0) {
      Serial.print(":");
    }
    if (mac[i] < 16) {
      Serial.print("0");
    }
    Serial.print(mac[i], HEX);
  }
  Serial.println();
}

void wifi_setup() {
  // check for the WiFi module:
  if (WiFi.status() == WL_NO_MODULE) {
    Serial.println("Communication with WiFi module failed!");
    // don't continue
    while (true);
  }

  String fv = WiFi.firmwareVersion();
  if (fv < WIFI_FIRMWARE_LATEST_VERSION) {
    Serial.println("Please upgrade the firmware");
  }

  // Set static IP configuration
  WiFi.config(STATIC_IP, GATEWAY, SUBNET);

  // attempt to connect to WiFi network:
  while (status != WL_CONNECTED) {
    Serial.print("Attempting to connect to WPA SSID: ");
    Serial.println(ssid);
    // Connect to WPA/WPA2 network:
    status = WiFi.begin(ssid, pass);

    // wait 10 seconds for connection:
    delay(10000);
  }

  // you're connected now, so print out the data:
  Serial.println("You're connected to the network:");
  print_current_net();

  server.begin();                           // start the web server on port 80
}

int extract_steps(String input_string) {
  int number = 0;
  bool is_number_started = false;
  
  // Iterate over each character in the string
  for (int i = 0; i < input_string.length(); i++) {
    char c = input_string.charAt(i);
    
    // If a digit is encountered, start extracting the number
    if (isdigit(c)) {
      number = number * 10 + (c - '0');
      is_number_started = true;
    } 
    // If a non-digit is encountered after starting to extract the number, break
    else if (is_number_started) {
      break;
    }
  }
  
  return number;
}

void setup() {
  #if DEBUG == TRUE
    Serial.begin(9600);

    while (!Serial) {
        // wait for Serial to become active
    }
  #endif
  analogReadResolution(14);
  driver_one_button_move_forth.attach(gpio_driver_one_button_move_forth, INPUT_PULLUP);
  driver_one_button_move_forth.interval(DEBOUNCE_INTERVAL);
  driver_one_button_move_forth.setPressedState(LOW);
  
  driver_one_button_move_back.attach(gpio_driver_one_button_move_back, INPUT_PULLUP);
  driver_one_button_move_back.interval(DEBOUNCE_INTERVAL);
  driver_one_button_move_back.setPressedState(LOW);
  
  driver_two_button_move_forth.attach(gpio_driver_two_button_move_forth, INPUT_PULLUP);
  driver_two_button_move_forth.interval(DEBOUNCE_INTERVAL);
  driver_two_button_move_forth.setPressedState(LOW);
  
  driver_two_button_move_back.attach(gpio_driver_two_button_move_back, INPUT_PULLUP);
  driver_two_button_move_back.interval(DEBOUNCE_INTERVAL);
  driver_two_button_move_back.setPressedState(LOW);
  
  pinMode (gpio_driver_one_direction, OUTPUT);
  pinMode (gpio_driver_two_direction, OUTPUT);

  pinMode (gpio_driver_one_enable, OUTPUT);
  pinMode (gpio_driver_two_enable, OUTPUT);

  digitalWrite(gpio_driver_one_enable, LOW);
  digitalWrite(gpio_driver_one_enable, LOW);

  pinMode (gpio_drivers_pulse_int, INPUT);

  // Homing switch setup
  pinMode(gpio_home_left, INPUT_PULLUP);   // aktiv LOW → tryk = 0

  frequency = 10000.0f;
  duty_cycle = 0.0f;
  PWM_Instance.begin(frequency, 0.0f);
  PWM_Instance.pulse_perc(duty_cycle);

  wifi_setup();
}

void attach_pulse_interrupt() {
  // Add pin change interrupt for sampling when the PWM is ON
  attachInterrupt(digitalPinToInterrupt(gpio_drivers_pulse_int), pulse_isr, FALLING);
}

void detach_pulse_interrupt() {
  // Remove pin change interrupt when the PWM is OFF
  detachInterrupt(digitalPinToInterrupt(gpio_drivers_pulse_int));
}

void pulse_isr() {
  if (steps_left > 0) {
    steps_left--;
  } else {
    busy = false;
    is_pwm_suspended = true;
    PWM_Instance.suspend();

    frequency = 0.0f;
    duty_cycle = 0.0f;
    period = 0;

    driver_select = 0;
    current_direction = none;
  }
}

void check_for_webserver_client() {
  WiFiClient client = server.available();   // listen for incoming clients

  if (client) {                             // if you get a client,
    Serial.println();           // print a message out the serial port
    Serial.println("New Request...");           // print a message out the serial port
    String currentLine = "";                // make a String to hold incoming data from the client
    status_request = false;
    status_adc_request = false;
    while (client.connected()) {            // loop while the client's connected
      if (client.available()) {             // if there's bytes to read from the client,
        char c = client.read();             // read a byte, then
        Serial.write(c);                    // print it out to the serial monitor

        if (c == '\n') {                    // if the byte is a newline character
          // if the current line is blank, you got two newline characters in a row.
          // that's the end of the client HTTP request, so send a response:
          if (currentLine.length() == 0) {
            // HTTP headers always start with a response code (e.g. HTTP/1.1 200 OK)
            // and a content-type so the client knows what's coming, then a blank line:
            client.println("HTTP/1.1 200 OK");
            client.println("Content-type:text/html");
            client.println();

            // the content of the HTTP response follows the header:
            if (status_request) {
              if (busy) {
                client.print("True");
              } else {
                client.print("False");
              }

              status_request = false;
            } else if (status_adc_request) {

              client.print("ADC: ");
              client.println(adc_sensor_value);

              client.print("STATUS: ");
              if (busy) {
                client.println("RUNNING");
              } else {
                client.println("IDLE");
              }

              status_adc_request = false;


            } else if (auto_request) {
                client.print("True");
                auto_request = false;
            } else if (normal_request) {
                client.print("True");
                normal_request = false;
            } else {
              client.print("<p style=\"font-size:7vw;\"><a href=\"/UP\">UP</a><br></p>");
              client.print("<p style=\"font-size:7vw;\"><a href=\"/DOWN\">DOWN</a><br></p>");
              client.print("<p style=\"font-size:7vw;\"><a href=\"/LEFT\">LEFT</a><br></p>");
              client.print("<p style=\"font-size:7vw;\"><a href=\"/RIGHT\">RIGHT</a><br></p>");
              // The HTTP response ends with another blank line:
              client.println();
            }

            // break out of the while loop:
            break;
          } else {    // if you got a newline, then clear currentLine:
            currentLine = "";
          }
        } else if (c != '\r') {  // if you got anything else but a carriage return character,
          currentLine += c;      // add it to the end of the currentLine
        }

        // Check the client request:
        if (currentLine.endsWith("HTTP/1.1") && c == '\r') {
          if (currentLine.startsWith("GET /UP") && auto_calibrating) {
            Serial.println();
            Serial.print("Direction: ");
            Serial.println("UP");
            busy = true;
            steps_left = extract_steps(currentLine);
            Serial.print("Steps Left: ");
            Serial.println(steps_left);
            current_direction = up;
          } else if (currentLine.startsWith("GET /DOWN") && auto_calibrating) {
            Serial.println();
            Serial.print("Direction: ");
            Serial.println("DOWN");
            busy = true;
            steps_left = extract_steps(currentLine);
            Serial.print("Steps Left: ");
            Serial.println(steps_left);
            current_direction = down;
          } else if (currentLine.startsWith("GET /LEFT") && auto_calibrating) {
            Serial.println();
            Serial.print("Direction: ");
            Serial.println("LEFT");
            busy = true;
            steps_left = extract_steps(currentLine);
            Serial.print("Steps Left: ");
            Serial.println(steps_left);
            current_direction = left;
          } else if (currentLine.startsWith("GET /RIGHT") && auto_calibrating) {
            Serial.println();
            Serial.print("Direction: ");
            Serial.println("RIGHT");
            busy = true;
            steps_left = extract_steps(currentLine);
            Serial.print("Steps Left: ");
            Serial.println(steps_left);
            current_direction = right;
          } else if (currentLine.startsWith("GET /STATUS") && auto_calibrating) {
            Serial.println();
            Serial.println("STATUS");
            status_request = true;
            Serial.print("Steps Left: ");
            Serial.println(steps_left);

          } else if (currentLine.startsWith("GET /ADC") && auto_calibrating) {
            Serial.println();
            Serial.println("STATUS_ADC");
            status_adc_request = true;
          
          } else if (currentLine.startsWith("GET /AUTO")) {
            Serial.println();
            Serial.println("AUTO");
            auto_request = true;
            auto_calibrating = true;
            attach_pulse_interrupt();
            Serial.print("Steps Left: ");
            Serial.println(steps_left);
          } else if (currentLine.startsWith("GET /NORMAL") && auto_calibrating) {
            Serial.println();
            Serial.println("NORMAL");
            normal_request = true;
            auto_calibrating = false;
            detach_pulse_interrupt();
            Serial.print("Steps Left: ");
            Serial.println(steps_left);
            current_direction = none;
          }
        }      
      }      
    }

    // close the connection:
    client.stop();
    Serial.println("Client disconnected...");
  }
}

bool home_left_triggered() {
  // aktiv LOW → tryk = TRUE
  return digitalRead(gpio_home_left) == LOW;
}

void loop() {

    // Læs ADC-sensor (PDA36A2 – senere)
  adc_sensor_value = analogRead(gpio_adc_sensor);


  uint16_t potentiometer_value = analogRead(gpio_speed_control);

  // MANUEL MODE (knapper på boksen)
  if (!auto_calibrating) {

    if (potentiometer_value > 5) {
      // Potmeter over minimum → tillad manuel styring
      read_buttons();
      frequency = map(potentiometer_value, 0, 1023, 10, 15000);

      // --- DRIVER ONE: MOVE FORWARD ---
      if (driver_one_button_move_forth.isPressed() &&
          !driver_one_button_move_back.isPressed()) {

        #if DEBUG == TRUE && DEBUG_PWM == TRUE
          Serial.println("driver_one_button_move_forth pressed");
        #endif

        driver_one_current_direction = HIGH;
        driver_select = 1;
        start_pwm_when_suspended();
      }

      // --- DRIVER ONE: MOVE BACK (kun hvis homing switch IKKE er aktiv) ---
      else if (driver_one_button_move_back.isPressed() &&
               !driver_one_button_move_forth.isPressed() &&
               !home_left_triggered()) {

        #if DEBUG == TRUE && DEBUG_PWM == TRUE
          Serial.println("driver_one_button_move_back pressed");
        #endif

        driver_one_current_direction = LOW;
        driver_select = 1;
        start_pwm_when_suspended();
      }

      // --- DRIVER ONE: MOVE BACK men homing switch ER aktiv → stop straks ---
      else if (driver_one_button_move_back.isPressed() &&
               home_left_triggered()) {

        #if DEBUG == TRUE
          Serial.println("HOMING SWITCH (LEFT) HIT – stopping motor");
        #endif

        is_pwm_suspended = true;
        PWM_Instance.suspend();
        frequency = 0;
        duty_cycle = 0;
        driver_select = 0;
      }

      // --- DRIVER TWO: MOVE FORWARD ---
      else if (driver_two_button_move_forth.isPressed() &&
               !driver_two_button_move_back.isPressed()) {

        #if DEBUG == TRUE && DEBUG_PWM == TRUE
          Serial.println("driver_two_button_move_forth pressed");
        #endif

        driver_two_current_direction = HIGH;
        driver_select = 2;
        start_pwm_when_suspended();
      }

      // --- DRIVER TWO: MOVE BACK ---
      else if (driver_two_button_move_back.isPressed() &&
               !driver_two_button_move_forth.isPressed()) {

        #if DEBUG == TRUE && DEBUG_PWM == TRUE
          Serial.println("driver_two_button_move_back pressed");
        #endif

        driver_two_current_direction = LOW;
        driver_select = 2;
        start_pwm_when_suspended();
      }

      // --- INGEN KNAPPER → STOP PWM ---
      else {

        is_pwm_suspended = true;
        PWM_Instance.suspend();

        frequency = 0.0f;
        duty_cycle = 0.0f;
        period = 0;
        driver_select = 0;
      }

    } else {
      // Potmeter helt i bund → manuel styring slukket
      is_pwm_suspended = true;
      PWM_Instance.suspend();

      frequency = 0.0f;
      duty_cycle = 0.0f;
      period = 0;
      driver_select = 0;
    }

  // AUTO MODE (web / Python / alignment)
  } else {

    if (current_direction == up) {
      #if DEBUG == TRUE && DEBUG_PWM == TRUE
        Serial.println("AUTO Move Up");
      #endif

      driver_one_current_direction = LOW;   // samme retning som i den gamle kode
      driver_select = 1;
      start_pwm_when_suspended();

    } else if (current_direction == down) {
      #if DEBUG == TRUE && DEBUG_PWM == TRUE
        Serial.println("AUTO Move Down");
      #endif

      driver_one_current_direction = HIGH;
      driver_select = 1;
      start_pwm_when_suspended();

    } else if (current_direction == left) {
      #if DEBUG == TRUE && DEBUG_PWM == TRUE
        Serial.println("AUTO Move Left");
      #endif

      driver_two_current_direction = LOW;
      driver_select = 2;
      start_pwm_when_suspended();

    } else if (current_direction == right) {
      #if DEBUG == TRUE && DEBUG_PWM == TRUE
        Serial.println("AUTO Move Right");
      #endif

      driver_two_current_direction = HIGH;
      driver_select = 2;
      start_pwm_when_suspended();

    } else {
      // Ingen aktiv auto-retning → stop
      busy = false;
      is_pwm_suspended = true;
      PWM_Instance.suspend();

      frequency = 0.0f;
      duty_cycle = 0.0f;
      period = 0;

      driver_select = 0;
      current_direction = none;
    }
  }

  // RETNINGS-PINS TIL DRIVERNE
  digitalWrite(gpio_driver_one_direction, driver_one_current_direction);
  digitalWrite(gpio_driver_two_direction, driver_two_current_direction);

  #if DEBUG == TRUE && DEBUG_PWM == TRUE
    Serial.print("frequency: ");
    Serial.print(frequency);
    Serial.print(" - period: ");
    Serial.print(period);
    Serial.print(" - duty_cycle: ");
    Serial.println(duty_cycle);
  #endif

  // Hvis du vil undgå spam, så lad denne være kommenteret:
  // Serial.println(duty_cycle);

  // ENABLE / DISABLE DRIVERNE
  if (driver_select == 1) {
    digitalWrite(gpio_driver_one_enable, LOW);
    digitalWrite(gpio_driver_two_enable, HIGH);
  } else if (driver_select == 2) {
    digitalWrite(gpio_driver_one_enable, HIGH);
    digitalWrite(gpio_driver_two_enable, LOW);
  } else {
    digitalWrite(gpio_driver_one_enable, LOW);
    digitalWrite(gpio_driver_two_enable, LOW);
  }

  // PWM OPDATERING
  if (!is_pwm_suspended) {
    PWM_Instance.period_us(period);
    PWM_Instance.pulse_perc(duty_cycle);
  }

  // HÅNDTER WEBREQUESTS
  check_for_webserver_client();
}
