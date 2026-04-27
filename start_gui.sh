#!/bin/bash

cd ~/chat-bot || exit

make client_gui
./build/chat_gui
