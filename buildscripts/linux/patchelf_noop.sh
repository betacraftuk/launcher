#!/bin/sh

case "$1" in
    --print-rpath) exit 0 ;;
    --set-rpath) exit 0 ;;
    *) exit 1 ;;
esac
