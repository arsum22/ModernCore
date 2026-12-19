:: Copyright (c) 2026 Softik Inquisitor (https://t.me/softik_inquisitor). SPDX-License-Identifier: CC-BY-NC-SA-4.0 (see LICENSE).
:: Local verification, regression test & FPS benchmark pipeline.
:: Usage:
::   check.bat                 -> full pipeline (LOC + build + all tests + GPU/CPU FPS bench + baseline diff)
::   check.bat fast            -> LOC + build + all unit/shader/WARP-GPU tests (skip hardware bench)
::   check.bat bench           -> hardware GPU/CPU FPS benchmark + baseline diff only
::   check.bat save-baseline   -> full pipeline + save current FPS/ms numbers as local baseline
::                                (run once per machine: the bench gates compare against it and never
::                                 create it on their own, so a clean build\ tree fails loudly instead of
::                                 silently adopting today's numbers as the reference)
::   check.bat analyze         -> MSVC /analyze static analysis audit across src/
@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\check_pipeline.ps1" %*
exit /b %ERRORLEVEL%
