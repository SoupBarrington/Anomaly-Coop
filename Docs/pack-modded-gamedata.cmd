@echo off
rem Этап 0. Пакует gamedata дерева движка в 00_modded_exes_gamedata.db0.
rem Так же делает GitHub Action ветки all-in-one-vs2022-wpo:
rem копирует gamedata в compressor\gamedata и запускает xrCompress.
rem
rem Без этого архива новый exe входит на локацию, рисует HUD и оставляет
rem мир чёрным: кадр не находит шейдеры r3 (hdr10_*.ps, combine_2_naa.ps)
rem и подставляет заглушку.
rem
rem Результат:
rem   Engine\xray-monolith\compressor\00_modded_exes_gamedata.db0
rem Скрипт не копирует архив в Game\db\mods. Это отдельный шаг после снимка.

set "ROOT=E:\utor dwnlds\Anomaly\Engine\xray-monolith"
set "COMP=%ROOT%\compressor"

rem Временная копия. compressor\gamedata в репозиторий движка не входит.
if exist "%COMP%\gamedata" rmdir /s /q "%COMP%\gamedata"
mkdir "%COMP%\gamedata"
xcopy "%ROOT%\gamedata" "%COMP%\gamedata\" /e /i /q
if errorlevel 1 exit /b 1

rem Старый архив рядом с упаковщиком мешал бы понять, что сжатие прошло сейчас.
if exist "%COMP%\gamedata.db0" del /f /q "%COMP%\gamedata.db0"
if exist "%COMP%\00_modded_exes_gamedata.db0" del /f /q "%COMP%\00_modded_exes_gamedata.db0"

rem Рабочий каталог обязан быть compressor: xrCompress.exe и build_patch.ltx лежат здесь.
pushd "%COMP%"
call "! compress_gamedata.cmd"
set "PACK_ERR=%ERRORLEVEL%"
popd
if not "%PACK_ERR%"=="0" exit /b %PACK_ERR%

if not exist "%COMP%\gamedata.db0" (
  echo pack-modded-gamedata: gamedata.db0 не появился
  exit /b 1
)

ren "%COMP%\gamedata.db0" "00_modded_exes_gamedata.db0"

rem Временную копию удаляем, чтобы git-статус движка не показал лишнее дерево.
rmdir /s /q "%COMP%\gamedata"
echo pack-modded-gamedata: %COMP%\00_modded_exes_gamedata.db0
exit /b 0
