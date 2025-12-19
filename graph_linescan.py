import csv
import matplotlib.pyplot as plt

x = []
y = []
adc = []

# read CSV
with open("matrix_scan.csv", newline="") as f:
    reader = csv.DictReader(f)
    for row in reader:
        x.append(float(row["x_pos"]))
        y.append(float(row["y_pos"]))
        adc.append(float(row["adc"]))

# create scatter plot
plt.figure()
plt.scatter(x, y, c=adc)
plt.colorbar(label="ADC value")

plt.xlabel("X position (steps)")
plt.ylabel("Y position (steps)")
plt.title("Matrix scan – light intensity distribution")

plt.show()
