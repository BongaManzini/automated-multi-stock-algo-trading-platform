//+------------------------------------------------------------------+
//|                                             AlgoEngineBridge.mq5 |
//|   Free Local Bridge between MetaTrader 5 & C++20 algo_engine     |
//|   Setup: Tools -> Options -> Expert Advisors ->                  |
//|          Allow WebRequest for URL: http://127.0.0.1:8080         |
//+------------------------------------------------------------------+
#property strict
#include <Trade\Trade.mqh>

input string EngineUrl = "http://127.0.0.1:8080";
input int    PollIntervalSec = 2;
input int    MagicNumber = 808001;

CTrade trade;

string JsonEscape(string s) {
   StringReplace(s, "\\", "\\\\");
   StringReplace(s, "\"", "\\\"");
   return s;
}

string BuildSyncPayload(string acksJson) {
   string acctNum = IntegerToString(AccountInfoInteger(ACCOUNT_LOGIN));
   string curr    = AccountInfoString(ACCOUNT_CURRENCY);
   double bal     = AccountInfoDouble(ACCOUNT_BALANCE);
   double eq      = AccountInfoDouble(ACCOUNT_EQUITY);
   double freeM   = AccountInfoDouble(ACCOUNT_MARGIN_FREE);
   double marg    = AccountInfoDouble(ACCOUNT_MARGIN);

   string posArr = "[";
   int totalPos = PositionsTotal();
   for(int i = 0; i < totalPos; i++) {
      ulong ticket = PositionGetTicket(i);
      if(ticket == 0) continue;
      if(StringLen(posArr) > 1) posArr += ",";
      string sym = PositionGetString(POSITION_SYMBOL);
      long ptype = PositionGetInteger(POSITION_TYPE);
      string side = (ptype == POSITION_TYPE_SELL) ? "SHORT" : "LONG";
      double vol = PositionGetDouble(POSITION_VOLUME);
      double op  = PositionGetDouble(POSITION_PRICE_OPEN);
      double cp  = PositionGetDouble(POSITION_PRICE_CURRENT);
      double pl  = PositionGetDouble(POSITION_PROFIT);
      posArr += StringFormat("{\"symbol\":\"%s\",\"side\":\"%s\",\"volume\":%.2f,\"openPrice\":%.5f,\"currentPrice\":%.5f,\"profit\":%.2f}",
                             JsonEscape(sym), side, vol, op, cp, pl);
   }
   posArr += "]";

   MqlRates rates[];
   ArraySetAsSeries(rates, true);
   int copied = CopyRates(_Symbol, PERIOD_M5, 0, 120, rates);
   string candleArr = "[";
   for(int i = copied - 1; i >= 0; i--) {
      if(StringLen(candleArr) > 1) candleArr += ",";
      string ts = TimeToString(rates[i].time, TIME_DATE|TIME_SECONDS);
      StringReplace(ts, ".", "-");
      StringReplace(ts, " ", "T");
      ts += "Z";
      candleArr += StringFormat("{\"time\":\"%s\",\"open\":%.5f,\"high\":%.5f,\"low\":%.5f,\"close\":%.5f,\"volume\":%I64d}",
                                ts, rates[i].open, rates[i].high, rates[i].low, rates[i].close, rates[i].tick_volume);
   }
   candleArr += "]";

   return StringFormat(
      "{\"accountNumber\":\"%s\",\"currency\":\"%s\",\"balance\":%.2f,\"equity\":%.2f,\"freeMargin\":%.2f,\"margin\":%.2f,\"symbol\":\"%s\",\"timeframe\":\"5m\",\"positions\":%s,\"candles\":%s,\"acks\":%s}",
      acctNum, JsonEscape(curr), bal, eq, freeM, marg, JsonEscape(_Symbol), posArr, candleArr, acksJson
   );
}

string ExtractJsonString(string obj, string key) {
   string pat = "\"" + key + "\":\"";
   int p = StringFind(obj, pat);
   if(p < 0) return "";
   p += StringLen(pat);
   int e = StringFind(obj, "\"", p);
   if(e < 0) return "";
   return StringSubstr(obj, p, e - p);
}

double ExtractJsonDouble(string obj, string key) {
   string pat = "\"" + key + "\":";
   int p = StringFind(obj, pat);
   if(p < 0) return 0.0;
   p += StringLen(pat);
   int e1 = StringFind(obj, ",", p);
   int e2 = StringFind(obj, "}", p);
   int e = (e1 >= 0 && (e2 < 0 || e1 < e2)) ? e1 : e2;
   if(e < 0) return 0.0;
   return StringToDouble(StringSubstr(obj, p, e - p));
}

string ExecuteBridgeCommands(string pollJson) {
   string acks = "[";
   int pos = 0;
   while(true) {
      int start = StringFind(pollJson, "{", pos);
      if(start < 0) break;
      int end = StringFind(pollJson, "}", start);
      if(end < 0) break;
      string obj = StringSubstr(pollJson, start, end - start + 1);
      pos = end + 1;

      string cmdId = ExtractJsonString(obj, "commandId");
      if(cmdId == "") continue;

      string action = ExtractJsonString(obj, "action");
      string sym    = ExtractJsonString(obj, "symbol");
      string side   = ExtractJsonString(obj, "side");
      double vol    = ExtractJsonDouble(obj, "volume");
      double sl     = ExtractJsonDouble(obj, "stopLoss");
      double tp     = ExtractJsonDouble(obj, "takeProfit");

      bool ok = false;
      if(action == "CLOSE_SYMBOL") {
         ok = trade.PositionClose(sym);
      } else if(action == "ORDER") {
         if(side == "SELL") ok = trade.Sell(vol, sym, 0.0, sl, tp, "AlgoEngine");
         else               ok = trade.Buy(vol, sym, 0.0, sl, tp, "AlgoEngine");
      }

      if(StringLen(acks) > 1) acks += ",";
      acks += StringFormat("{\"orderId\":\"%s\",\"symbol\":\"%s\",\"side\":\"%s\",\"volume\":%.2f,\"filledVolume\":%.2f,\"status\":\"%s\",\"error\":\"%s\"}",
                           JsonEscape(cmdId), JsonEscape(sym), side, vol, ok ? vol : 0.0,
                           ok ? "filled" : "rejected", ok ? "" : IntegerToString(GetLastError()));
   }
   acks += "]";
   return acks;
}

int OnInit() {
   trade.SetExpertMagicNumber(MagicNumber);
   EventSetTimer(PollIntervalSec);
   return(INIT_SUCCEEDED);
}

void OnDeinit(const int reason) {
   EventKillTimer();
}

void OnTimer() {
   char post[], result[];
   string headers = "Content-Type: application/json\r\n";
   string resHeaders;

   // 1. Poll pending commands from C++ algo_engine
   int pollCode = WebRequest("GET", EngineUrl + "/mt5/bridge/poll", headers, 3000, post, result, resHeaders);
   string acks = "[]";
   if(pollCode == 200) {
      string pollBody = CharArrayToString(result);
      acks = ExecuteBridgeCommands(pollBody);
   }

   // 2. Sync live account, positions, candles, and acks back to C++ algo_engine
   string payload = BuildSyncPayload(acks);
   StringToCharArray(payload, post, 0, StringLen(payload));
   WebRequest("POST", EngineUrl + "/mt5/bridge/sync", headers, 3000, post, result, resHeaders);
}
//+------------------------------------------------------------------+
