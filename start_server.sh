#!/bin/bash

cd ~/chat-bot || exit

echo "=== ЗАПУСК СЕРВЕРА ==="
echo "Сервер запущен. Нажмите Ctrl+C для остановки."
echo ""

make server
./build/server
