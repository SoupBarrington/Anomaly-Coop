@echo off
rem Этап 0 контракта Docs\slice-a.md.
rem Собирает чистый xray-monolith (коммит c57fe5b, ветка all-in-one-vs2022-wpo)
rem конфигурацией DX11-AVX|x64 и набором инструментов v143.
rem Кооп в этой сборке не участвует: команд host и join в дереве нет.
rem
rem Rebuild, а не обычный Build. Каталог _build переживает откат исходников,
rem и в нём могли остаться объектные файлы старого коопа. Rebuild выбрасывает
rem их и компилирует текущее дерево заново.
rem
rem Готовый exe появляется здесь:
rem   Engine\xray-monolith\_build\_game\bin_dbg\AnomalyDX11AVX.exe
rem Скрипт сам в Game\bin его не кладёт. Перед копированием нужен снимок
rem по Docs\backups.md.

rem Окружение MSVC x64 из Build Tools 2022. Без него msbuild не видит v143.
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64
if errorlevel 1 exit /b 1

rem WindowsTargetPlatformVersion зафиксирован: на этой машине стоит SDK 10.0.26100.0.
rem PlatformToolset=v143 дублирует то, что уже записано в vcxproj, чтобы
rem случайный выбор более нового набора не подменил компилятор.
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\MSBuild.exe" ^
  "E:\utor dwnlds\Anomaly\Engine\xray-monolith\src\engine-vs2022.sln" ^
  /m /t:Rebuild ^
  /p:Configuration=DX11-AVX /p:Platform=x64 /p:PlatformToolset=v143 ^
  /p:WindowsTargetPlatformVersion=10.0.26100.0 ^
  /v:m ^
  /fl /flp:"logfile=E:\utor dwnlds\Anomaly\Engine\xray-monolith\_build\dx11-avx.log;verbosity=minimal"
exit /b %ERRORLEVEL%
