@echo off
"%ZIG%" cc -target x86_64-windows-gnu -fno-sanitize=undefined %*
