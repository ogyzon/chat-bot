#!/bin/bash

cd /home/vanas/course_project

echo "=== ЗАПУСК СЕРВЕРА ==="
echo "Сервер запущен. Нажмите Ctrl+C для остановки."
echo ""

make server
./build/server
