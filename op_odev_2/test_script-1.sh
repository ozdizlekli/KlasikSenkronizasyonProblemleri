#!/bin/bash

echo "Compiling projects..."
gcc it_support.c -o it_support -lpthread
gcc ai_researchers.c -o ai_researchers -lpthread

echo -e "\n--- Running Problem 1: Sleeping IT Support ---"
./it_support

echo -e "\n--- Running Problem 2: AI Researchers and GPUs ---"
for mode in 1 2 3 4; do
    echo -e "\nTesting Mode $mode..."
    ./ai_researchers $mode
    sleep 1
done

echo -e "\nAll tests completed!"
