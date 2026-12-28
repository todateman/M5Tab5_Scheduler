// 機種依存部の入口。platformio.ini の build_flags で BOARD_* を指定する。
//
// 各ボードは namespace board に同じ関数・定数を用意する:
//   begin / update / touch / push / createPng … 画面とタッチ
//   clockBegin / clockGet / clockSet / clockInitial … 時計
//   storageBegin / storageCached / storageDetail / readCsv … schedule.csv の読み込み
//   readFile … SD 直下のファイル（読み仮名）の読み込み
//   speaker / speakerBegin / speakerCheck / speakerChime … 読み上げの出力先
//   wifiPrepare … WiFi 開始前の準備
#pragma once

#if defined(BOARD_SENSECAP_D1)
  #if defined(SIM_BUILD)
    #include "board_d1_sim.h"   // tools/sim/stubs
  #else
    #include "board_d1.h"
  #endif
#elif defined(BOARD_TAB5)
  #include "board_tab5.h"
#else
  #error "BOARD_TAB5 か BOARD_SENSECAP_D1 を定義してください（platformio.ini の build_flags）"
#endif
