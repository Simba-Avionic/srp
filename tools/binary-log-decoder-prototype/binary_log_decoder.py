import json
import numpy as np
import argparse
import sys

parser = argparse.ArgumentParser(description="Binary log decoder")
parser.add_argument("log", help="binary log file")
parser.add_argument("schema", help="JSON file with dataframe scheme")
parser.add_argument("-o", "--output", default="log.csv", help="result CSV")
args = parser.parse_args()

try:
    with open(args.schema) as file:
        scheme = json.load(file)
except FileNotFoundError:
    sys.exit(f"Error: file {args.schema} not found")

fields = scheme["fields"]

try:
    with open(args.log, "rb") as file:
        binaryLog = file.read()
except FileNotFoundError:
    sys.exit(f"Error: file {args.log} not found")

with open(args.output, "w", encoding="utf-8") as file_csv:
    fieldNames = []
    for field in fields:
        fieldNames.append(field["name"])
    file_csv.write(";".join(fieldNames) + "\n")

    dataTypes = []
    for field in fields:
        dataTypes.append(field["type"])

    frameSize = sum(np.dtype(t).itemsize for t in dataTypes)

    position = 0
    while position + frameSize <= len(binaryLog):
        for i in range(len(fieldNames)):
            fieldSize = np.dtype(dataTypes[i]).itemsize
            fieldBytes = binaryLog[position: position + fieldSize]
            value = np.frombuffer(fieldBytes, dtype=dataTypes[i])[0]

            file_csv.write(str(value))
            if i < len(fieldNames) - 1:
                file_csv.write(";")
            else:
                file_csv.write("\n")

            position = position + fieldSize

if position < len(binaryLog):
    print("Warning: Binary log length does not match up")

print(f"Saved to {args.output}")
