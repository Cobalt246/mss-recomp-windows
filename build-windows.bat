@echo off
rem Build Mario Super Sluggers for Windows: double-click, or drop your disc image (.wbfs / .iso) onto this file.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\build-windows.ps1" -Game "%~1"
