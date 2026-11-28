@echo off
setlocal
set "SRC=Server\MyDll"
set "OUT=build\mydll-vc6"
if not exist "%SRC%\build_vc6.bat" exit /b 2
if not exist "%OUT%" mkdir "%OUT%"
if not exist "%OUT%" exit /b 2
set "FLAGS_BASE=/nologo /MT /W4 /WX /Od /D_WIN32_WINNT=0x0502 /I%SRC%\src"
set "FLAGS=%FLAGS_BASE% /Fo%OUT%\"
set "PROTOCOL=%SRC%\src\Protocol\Selection.cpp %SRC%\src\Protocol\SelectionList.cpp %SRC%\src\Protocol\Wire.cpp %SRC%\src\Protocol\WorldEntry.cpp"
set "CHARACTER_SETUP=%SRC%\src\CharacterSetup.cpp %SRC%\src\CharacterPostSetup.cpp %SRC%\src\Protocol\ExtendedCharacter.cpp"
set "CHARACTER_LOAD_SOURCES=%SRC%\src\CharacterLoadBinding.cpp %SRC%\src\CustomDbLoadReceiver.cpp %SRC%\src\CustomDbLoadDispatch.cpp %SRC%\src\CharacterSlotLifecycle.cpp %SRC%\src\Protocol\DataServerCharacter.cpp"
set "CHARACTER_TEST_SOURCES=%CHARACTER_LOAD_SOURCES% %SRC%\src\CharacterEntryContinuation.cpp"
set "WINDOW_OBSERVATION=%SRC%\src\WindowObservation.cpp user32.lib"
set "BOOT=%SRC%\src\Init.cpp %SRC%\src\BootHooks.cpp %SRC%\src\HostBoot.cpp %SRC%\src\GameServer102i.cpp %SRC%\src\BootOutcome.cpp %SRC%\src\Observer.cpp"
if "%~1"=="hooks-red" goto hooks_red
if "%~1"=="hooks" goto hooks
if "%~1"=="host-red" goto host_red
if "%~1"=="host" goto host
if "%~1"=="load" goto load
if "%~1"=="log" goto log
if "%~1"=="observer-red" goto observer_red
if "%~1"=="observer" goto observer
if "%~1"=="dll" goto dll
if "%~1"=="selection" goto selection
if "%~1"=="selection-tests" goto selection_tests
if "%~1"=="guild-entry-tests" goto guild_entry_tests
if "%~1"=="world-wire-tests" goto world_wire_tests
if "%~1"=="qualify-f1" goto qualify_f1
if "%~1"=="f1-async-tests" goto f1_async_tests
if "%~1"=="probe-f1-route" goto probe_f1_route
if "%~1"=="m1-tools" goto m1_tools
if "%~1"=="qualify-host-f1" goto qualify_host_f1
if "%~1"=="qualify-host-entry" goto qualify_host_entry
if "%~1"=="qualify-host-entry-relay" goto qualify_host_entry_relay
if "%~1"=="qualify-host-entry-async" goto qualify_host_entry_async
if "%~1"=="qualify-host-guild" goto qualify_host_guild
if "%~1"=="qualify-host-save" goto qualify_host_save
if "%~1"=="qualify-host-lifetime" goto qualify_host_lifetime
if "%~1"=="qualify-host-walk" goto qualify_host_walk
if "%~1"=="qualify-host-pair" goto qualify_host_pair
if "%~1"=="qualify-host-shop" goto qualify_host_shop
if "%~1"=="qualify-host-market" goto qualify_host_market
echo Usage: Server\MyDll\build_vc6.bat dll^|hooks^|host^|load^|log^|observer^|selection^|selection-tests^|guild-entry-tests^|world-wire-tests^|qualify-f1^|f1-async-tests^|probe-f1-route^|m1-tools^|qualify-host-f1^|qualify-host-entry^|qualify-host-entry-relay^|qualify-host-entry-async^|qualify-host-guild^|qualify-host-save^|qualify-host-lifetime^|qualify-host-walk^|qualify-host-pair^|qualify-host-shop^|qualify-host-market
exit /b 2

:hooks_red
cl %FLAGS% /DMYDLL_RED_HOOKS "%SRC%\tests\test_boot_hooks.cpp" /Fe"%OUT%\test_boot_hooks_red.exe" /link /BASE:0x00400000 /FIXED /SECTION:.landing,ERW
exit /b %ERRORLEVEL%

:hooks
cl %FLAGS% "%SRC%\tests\test_boot_hooks.cpp" "%SRC%\src\BootHooks.cpp" /Fe"%OUT%\test_boot_hooks.exe" /link /BASE:0x00400000 /FIXED /SECTION:.landing,ERW
exit /b %ERRORLEVEL%

:host_red
cl %FLAGS% /DMYDLL_HOST_TEST /DMYDLL_RED_HOST "%SRC%\tests\test_host_boot.cpp" "%SRC%\src\BootHooks.cpp" /Fe"%OUT%\test_host_boot_red.exe"
exit /b %ERRORLEVEL%

:host
cl %FLAGS% /DMYDLL_HOST_TEST "%SRC%\tests\test_host_boot.cpp" "%SRC%\src\BootHooks.cpp" "%SRC%\src\HostBoot.cpp" "%SRC%\src\BootOutcome.cpp" /Fe"%OUT%\test_host_boot.exe"
exit /b %ERRORLEVEL%

:load
cl %FLAGS% "%SRC%\tests\test_library_load.cpp" /Fe"%OUT%\test_library_load.exe"
exit /b %ERRORLEVEL%

:log
cl %FLAGS% "%SRC%\tests\test_boot_log.cpp" "%SRC%\src\BootOutcome.cpp" /Fe"%OUT%\test_boot_log.exe"
exit /b %ERRORLEVEL%

:observer_red
cl %FLAGS% /DMYDLL_RED_OBSERVER "%SRC%\tests\test_observer.cpp" /Fe"%OUT%\test_observer_red.exe"
exit /b %ERRORLEVEL%

:observer
cl %FLAGS% "%SRC%\tests\test_observer.cpp" "%SRC%\src\Observer.cpp" "%SRC%\src\BootHooks.cpp" /Fe"%OUT%\test_observer.exe"
exit /b %ERRORLEVEL%

:dll
cl %FLAGS% /LD %BOOT% /link /INCREMENTAL:NO /BASE:0x20000000 /DEF:"%SRC%\src\MyDll.def" /OUT:"%OUT%\MyDll.dll" /IMPLIB:"%OUT%\MyDll.lib"
exit /b %ERRORLEVEL%

:selection
if not exist "%OUT%\selection" mkdir "%OUT%\selection"
if not exist "%OUT%\selection" exit /b 2
cl %FLAGS_BASE% /Fo%OUT%\selection\ /DMYDLL_SELECTION /LD %BOOT% %CHARACTER_SETUP% "%SRC%\src\SelectionGateway.cpp" "%SRC%\src\TerrainBoot.cpp" %PROTOCOL% %WINDOW_OBSERVATION% /link /INCREMENTAL:NO /BASE:0x20000000 /DEF:"%SRC%\src\MyDll.def" /OUT:"%OUT%\selection\MyDll.dll" /IMPLIB:"%OUT%\selection\MyDll.lib" /MAP:"%OUT%\selection\MyDll.map"
exit /b %ERRORLEVEL%

:selection_tests
cl %FLAGS% "%SRC%\tests\test_selection.cpp" %PROTOCOL% /Fe"%OUT%\test_selection.exe"
if errorlevel 1 exit /b %ERRORLEVEL%
cl %FLAGS% "%SRC%\tests\test_selection_gateway.cpp" "%SRC%\src\SelectionGateway.cpp" "%SRC%\src\GameServer102i.cpp" "%SRC%\src\Observer.cpp" "%SRC%\src\BootHooks.cpp" %CHARACTER_TEST_SOURCES% %CHARACTER_SETUP% %PROTOCOL% %WINDOW_OBSERVATION% ws2_32.lib /Fe"%OUT%\test_selection_gateway.exe"
if errorlevel 1 exit /b %ERRORLEVEL%
cl %FLAGS% "%SRC%\tests\test_terrain_boot.cpp" "%SRC%\src\TerrainBoot.cpp" "%SRC%\src\BootOutcome.cpp" /Fe"%OUT%\test_terrain_boot.exe"
exit /b %ERRORLEVEL%

:guild_entry_tests
cl %FLAGS% "%SRC%\tests\test_guild_entry.cpp" "%SRC%\src\Protocol\GuildEntry.cpp" "%SRC%\src\M1GuildAttachment.cpp" /Fe"%OUT%\test_guild_entry.exe"
exit /b %ERRORLEVEL%

:world_wire_tests
cl %FLAGS% "%SRC%\tests\test_world_movement.cpp" "%SRC%\src\Protocol\WorldMovement.cpp" /Fe"%OUT%\test_world_movement.exe"
if errorlevel 1 exit /b %ERRORLEVEL%
cl %FLAGS% "%SRC%\tests\test_player_viewport.cpp" "%SRC%\src\Protocol\PlayerViewport.cpp" /Fe"%OUT%\test_player_viewport.exe"
if errorlevel 1 exit /b %ERRORLEVEL%
cl %FLAGS% "%SRC%\tests\test_npc_shop.cpp" "%SRC%\src\Protocol\NpcShop.cpp" "%SRC%\src\Protocol\WorldEntry.cpp" /Fe"%OUT%\test_npc_shop.exe"
exit /b %ERRORLEVEL%

:qualify_f1
set "QUALIFIER=%OUT%\f1-qualification"
if not exist "%QUALIFIER%" mkdir "%QUALIFIER%"
if not exist "%QUALIFIER%" exit /b 2
cl %FLAGS_BASE% /Fo%QUALIFIER%\ "%SRC%\tools\qualify_m1_customdb_f1.cpp" %CHARACTER_LOAD_SOURCES% %CHARACTER_SETUP% /Fe"%QUALIFIER%\qualify_m1_customdb_f1.exe" ws2_32.lib /link /subsystem:console,5.01
exit /b %ERRORLEVEL%

:f1_async_tests
set "QUALIFIER=%OUT%\f1-async-tests"
if not exist "%QUALIFIER%" mkdir "%QUALIFIER%"
if not exist "%QUALIFIER%" exit /b 2
cl %FLAGS_BASE% /Fo%QUALIFIER%\ /DMYDLL_M1_ASYNC_QUALIFICATION /DMYDLL_M1_SAVE_QUALIFICATION "%SRC%\tests\test_m1_f1_async.cpp" "%SRC%\src\M1CustomDbRoundTrip.cpp" %CHARACTER_LOAD_SOURCES% %CHARACTER_SETUP% /Fe"%QUALIFIER%\test_m1_f1_async.exe" ws2_32.lib /link /subsystem:console,5.01
exit /b %ERRORLEVEL%

:probe_f1_route
cl %FLAGS% "%SRC%\tools\probe_m1_relay_route.cpp" /Fe"%OUT%\probe_m1_relay_route.exe" ws2_32.lib /link /subsystem:console,5.01
exit /b %ERRORLEVEL%

:m1_tools
cl %FLAGS% "%SRC%\tools\capture_m1_ds_loopback.cpp" "%SRC%\src\Protocol\DataServerCharacter.cpp" /Fe"%OUT%\capture_m1_ds_loopback.exe" ws2_32.lib /link /subsystem:console,5.01
if errorlevel 1 exit /b %ERRORLEVEL%
cl %FLAGS% "%SRC%\tools\read_m1_guild_attachment.cpp" /Fe"%OUT%\read_m1_guild_attachment.exe" /link /subsystem:console,5.01
if errorlevel 1 exit /b %ERRORLEVEL%
cl %FLAGS% "%SRC%\tools\read_m1_stock_slot.cpp" /Fe"%OUT%\read_m1_stock_slot.exe" /link /subsystem:console,5.01
exit /b %ERRORLEVEL%

:qualify_host_market
set "QUALIFIER=%OUT%\host-market-qualification"
set "WALK_PROFILE=/DMYDLL_M2_WALK_QUALIFICATION /DMYDLL_M3_SHOP_QUALIFICATION /DMYDLL_M3_MARKET_QUALIFICATION %SRC%\src\Protocol\WorldMovement.cpp %SRC%\src\Protocol\NpcShop.cpp %SRC%\src\MarketQualification.cpp"
goto build_host_qualifier

:qualify_host_shop
set "QUALIFIER=%OUT%\host-shop-qualification"
set "WALK_PROFILE=/DMYDLL_M2_WALK_QUALIFICATION /DMYDLL_M3_SHOP_QUALIFICATION %SRC%\src\Protocol\WorldMovement.cpp %SRC%\src\Protocol\NpcShop.cpp %SRC%\src\NpcShopQualification.cpp"
goto build_host_qualifier

:qualify_host_pair
set "QUALIFIER=%OUT%\host-pair-qualification"
set "WALK_PROFILE=/DMYDLL_M2_WALK_QUALIFICATION /DMYDLL_M2_PAIR_QUALIFICATION %SRC%\src\Protocol\WorldMovement.cpp %SRC%\src\Protocol\PlayerViewport.cpp"
goto build_host_qualifier

:qualify_host_walk
set "QUALIFIER=%OUT%\host-walk-qualification"
set "WALK_PROFILE=/DMYDLL_M2_WALK_QUALIFICATION %SRC%\src\Protocol\WorldMovement.cpp"
goto build_host_qualifier

:qualify_host_entry
set "QUALIFIER=%OUT%\host-entry-qualification"
set "WALK_PROFILE=/DMYDLL_M1_ENTRY_QUALIFICATION"
goto build_host_qualifier

:qualify_host_entry_relay
set "QUALIFIER=%OUT%\host-entry-relay-qualification"
set "WALK_PROFILE=/DMYDLL_M1_ENTRY_QUALIFICATION /DMYDLL_M1_RELAY_QUALIFICATION"
goto build_host_qualifier

:qualify_host_entry_async
set "QUALIFIER=%OUT%\host-entry-async-qualification"
set "WALK_PROFILE=/DMYDLL_M1_ENTRY_QUALIFICATION /DMYDLL_M1_RELAY_QUALIFICATION /DMYDLL_M1_ASYNC_QUALIFICATION"
goto build_host_qualifier

:qualify_host_guild
set "QUALIFIER=%OUT%\host-guild-qualification"
set "WALK_PROFILE=/DMYDLL_M1_ENTRY_QUALIFICATION /DMYDLL_M1_RELAY_QUALIFICATION /DMYDLL_M1_ASYNC_QUALIFICATION /DMYDLL_M1_GUILD_QUALIFICATION %SRC%\src\M1GuildAttachment.cpp %SRC%\src\Protocol\GuildEntry.cpp"
goto build_host_qualifier

:qualify_host_save
set "QUALIFIER=%OUT%\host-save-qualification"
set "WALK_PROFILE=/DMYDLL_M1_ENTRY_QUALIFICATION /DMYDLL_M1_RELAY_QUALIFICATION /DMYDLL_M1_ASYNC_QUALIFICATION /DMYDLL_M1_SAVE_QUALIFICATION /DMYDLL_M1_WINDOW_LIFETIME %SRC%\src\M1WindowLifetime.cpp"
goto build_host_qualifier

:qualify_host_lifetime
set "QUALIFIER=%OUT%\host-lifetime-qualification"
set "WALK_PROFILE=/DMYDLL_M1_ENTRY_QUALIFICATION /DMYDLL_M1_RELAY_QUALIFICATION /DMYDLL_M1_ASYNC_QUALIFICATION /DMYDLL_M1_WINDOW_LIFETIME %SRC%\src\M1WindowLifetime.cpp"
goto build_host_qualifier

:qualify_host_f1
set "QUALIFIER=%OUT%\host-f1-qualification"
set "WALK_PROFILE="

:build_host_qualifier
if not exist "%QUALIFIER%" mkdir "%QUALIFIER%"
if not exist "%QUALIFIER%" exit /b 2
cl %FLAGS_BASE% /Fo%QUALIFIER%\ /DMYDLL_SELECTION /DMYDLL_M1_F1_QUALIFICATION /LD %WALK_PROFILE% %BOOT% %CHARACTER_SETUP% %CHARACTER_LOAD_SOURCES% "%SRC%\src\M1Qualification.cpp" "%SRC%\src\M1CustomDbRoundTrip.cpp" "%SRC%\src\SelectionGateway.cpp" "%SRC%\src\TerrainBoot.cpp" %PROTOCOL% %WINDOW_OBSERVATION% ws2_32.lib /link /INCREMENTAL:NO /BASE:0x20000000 /DEF:"%SRC%\src\MyDll.def" /OUT:"%QUALIFIER%\MyDll.dll" /IMPLIB:"%QUALIFIER%\MyDll.lib" /MAP:"%QUALIFIER%\MyDll.map"
exit /b %ERRORLEVEL%
