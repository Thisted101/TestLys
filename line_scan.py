import alignment_detection as align
import time
import csv
from datetime import datetime
import requests
import re
from alignment_detection import controller_url


def read_pda_value():
    try:
        response = requests.get(controller_url + "/ADC", timeout=0.5)
        if response.status_code == 200:
            text = response.text
            match = re.search(r'ADC:\s*(\d+)', text)
            if match:
                return int(match.group(1))
            else:
                print("ADC parse failed:", text)
        else:
            print("ADC bad response:", response.text)
    except Exception as e:
        print("ADC request failed:", e)
    return None

def measure_and_log(data, x_pos, y_pos):
    adc = read_pda_value()
    timestamp = datetime.now().isoformat()

    data.append([x_pos, y_pos, adc, timestamp])
    print(f"Measured → pos = ({x_pos}, {y_pos}) | ADC = {adc}")


def matrix_sweep(    HSTEP = 15,  VSTEP = 15,  HLINE = 5,  VLINE = 5):
    # HSTEP = 15        # horizontal step size
    # VSTEP = 15        # vertical step size
    #HLINE = 5         # number of horizontal points per row
    #VLINE = 5         # number of rows

    x_pos = 0
    y_pos = 0
    direction = "RIGHT"

    data = []

    print(f"Start position: ({x_pos}, {y_pos})")

    align.set_controller_to_auto_mode()

    for y in range(VLINE):
        print(f"\nStarting row {y}")

        # measure at start of row (0, 15, 30, ...)
        measure_and_log(data, x_pos, y_pos)

        # horizontal sweep
        for i in range(HLINE - 1):
            align.move_marker(direction, HSTEP)
            time.sleep(0.05)

            if direction == "RIGHT":
                x_pos += HSTEP
            else:
                x_pos -= HSTEP

            measure_and_log(data, x_pos, y_pos)

        # move up to next row (except after last row)
        if y < VLINE - 1:
            align.move_marker("UP", VSTEP)
            time.sleep(0.05)
            y_pos += VSTEP
            print(f"Moved UP → pos = ({x_pos}, {y_pos})")

        # reverse direction for next row
        direction = "LEFT" if direction == "RIGHT" else "RIGHT"

    print("\nSweep complete – returning to start")

    # return to start position
    if x_pos > 0:
        align.move_marker("LEFT", x_pos) 
    elif x_pos < 0:
        align.move_marker("RIGHT", abs(x_pos))

    time.sleep(0.05)

    if y_pos > 0:
        align.move_marker("DOWN", y_pos)
    elif y_pos < 0:
        align.move_marker("UP", abs(y_pos))

    time.sleep(0.05)
    align.set_controller_to_normal_mode()

    # save CSV
    with open("matrix_scan.csv", "w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["x_pos", "y_pos", "adc", "timestamp"])
        writer.writerows(data)

    print("CSV saved as matrix_scan.csv")
    print("Back at start position (0, 0)")


