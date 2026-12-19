import React, { useState, useEffect } from 'react';
import { 
  X, 
  Copy, 
  Check, 
  Radio, 
  Send, 
  Code2, 
  Sliders, 
  ShieldCheck, 
  AlertCircle, 
  Zap, 
  History, 
  Sparkles, 
  Terminal,
  ExternalLink,
  RefreshCw,
  TrendingUp,
  Cpu
} from 'lucide-react';

interface TradingViewWebhookModalProps {
  isOpen: boolean;
  onClose: () => void;
  selectedTicker: string;
  isBrokerLive?: boolean;
}

export const TradingViewWebhookModal: React.FC<TradingViewWebhookModalProps> = ({
  isOpen,
  onClose,
  selectedTicker,
  isBrokerLive = false
}) => {
  const [activeTab, setActiveTab] = useState<'guide' | 'pinescript' | 'tester' | 'activity'>('guide');
  const [selectedStrategy, setSelectedStrategy] = useState<'ema' | 'rsi' | 'breakout'>('ema');
  const [passphrase, setPassphrase] = useState<string>(() => {
    return localStorage.getItem('tv_webhook_passphrase') || 'my_tv_algo_secret_123';
  });
  const [testTicker, setTestTicker] = useState<string>(selectedTicker || 'AAPL');
  const [testAction, setTestAction] = useState<'BUY' | 'SELL'>('BUY');
  const [testQty, setTestQty] = useState<number>(1);
  const [isTesting, setIsTesting] = useState(false);
  const [testResult, setTestResult] = useState<any>(null);
  const [copiedKey, setCopiedKey] = useState<string | null>(null);
  const [recentEvents, setRecentEvents] = useState<any[]>([]);
  const [isLoadingEvents, setIsLoadingEvents] = useState(false);

  // Determine actual webhook URL
  const webhookUrl = typeof window !== 'undefined' 
    ? `${window.location.origin}/api/webhook/tradingview` 
    : 'http://localhost:5000/api/webhook/tradingview';

  // Persist passphrase
  useEffect(() => {
    localStorage.setItem('tv_webhook_passphrase', passphrase);
  }, [passphrase]);

  // Fetch recent webhook events
  const fetchEvents = async () => {
    setIsLoadingEvents(true);
    try {
      const res = await fetch('/api/webhook/tradingview/events');
      if (res.ok) {
        const data = await res.json();
        setRecentEvents(data.events || []);
      }
    } catch (e) {
      console.error('Failed to load webhook events:', e);
    } finally {
      setIsLoadingEvents(false);
    }
  };

  useEffect(() => {
    if (isOpen) {
      fetchEvents();
    }
  }, [isOpen, activeTab]);

  if (!isOpen) return null;

  const copyToClipboard = (text: string, key: string) => {
    navigator.clipboard.writeText(text);
    setCopiedKey(key);
    setTimeout(() => setCopiedKey(null), 2000);
  };

  // Generate Alert JSON template
  const alertJsonPayload = JSON.stringify({
    passphrase: passphrase,
    ticker: '{{ticker}}',
    action: '{{strategy.order.action}}',
    qty: 1,
    type: 'MARKET',
    price: '{{close}}',
    strategy: 'TradingView Pine Bot',
    comment: 'Triggered by {{ticker}} alert condition'
  }, null, 2);

  // Strategy Pine Script Templates
  const pineScripts = {
    ema: `//@version=5
strategy("Automated Multi-Stock Bot [EMA Ribbon]", overlay=true, margin_long=100, margin_short=100)

// 1. User Parameters
fastLen = input.int(9, "Fast EMA Length", minval=1)
slowLen = input.int(21, "Slow EMA Length", minval=1)
qty = input.int(1, "Order Quantity", minval=1)
webhookPass = input.string("${passphrase}", "Secret Passphrase")

// 2. Indicator Calculation
fastEMA = ta.ema(close, fastLen)
slowEMA = ta.ema(close, slowLen)

plot(fastEMA, "Fast EMA", color=color.new(color.teal, 0), linewidth=2)
plot(slowEMA, "Slow EMA", color=color.new(color.maroon, 0), linewidth=2)

// 3. Entry / Exit Conditions
longCondition  = ta.crossover(fastEMA, slowEMA)
shortCondition = ta.crossunder(fastEMA, slowEMA)

// 4. Execution & Webhook Alert Payloads
if (longCondition)
    strategy.entry("Long", strategy.long, qty=qty)
    alert('{"passphrase":"' + webhookPass + '","ticker":"' + syminfo.ticker + '","action":"BUY","qty":' + str.tostring(qty) + ',"price":' + str.tostring(close) + ',"strategy":"EMA Ribbon"}', alert.freq_once_per_bar_close)

if (shortCondition)
    strategy.entry("Short", strategy.short, qty=qty)
    alert('{"passphrase":"' + webhookPass + '","ticker":"' + syminfo.ticker + '","action":"SELL","qty":' + str.tostring(qty) + ',"price":' + str.tostring(close) + ',"strategy":"EMA Ribbon"}', alert.freq_once_per_bar_close)
`,
    rsi: `//@version=5
strategy("Automated Multi-Stock Bot [RSI Mean Reversion]", overlay=false, margin_long=100, margin_short=100)

// 1. Parameters
rsiLen = input.int(14, "RSI Length")
rsiOversold = input.int(30, "Oversold Level")
rsiOverbought = input.int(70, "Overbought Level")
qty = input.int(1, "Trade Quantity")
webhookPass = input.string("${passphrase}", "Secret Passphrase")

// 2. Calculations
rsiVal = ta.rsi(close, rsiLen)
plot(rsiVal, "RSI", color=color.purple, linewidth=2)
hline(rsiOverbought, "Overbought", color=color.red, linestyle=hline.style_dashed)
hline(rsiOversold, "Oversold", color=color.green, linestyle=hline.style_dashed)

// 3. Conditions: Buy when rebounding out of oversold, Sell when falling from overbought
buySignal = ta.crossover(rsiVal, rsiOversold)
sellSignal = ta.crossunder(rsiVal, rsiOverbought)

if (buySignal)
    strategy.entry("RSI_Long", strategy.long, qty=qty)
    alert('{"passphrase":"' + webhookPass + '","ticker":"' + syminfo.ticker + '","action":"BUY","qty":' + str.tostring(qty) + ',"price":' + str.tostring(close) + ',"strategy":"RSI Mean Reversion"}', alert.freq_once_per_bar_close)

if (sellSignal)
    strategy.entry("RSI_Short", strategy.short, qty=qty)
    alert('{"passphrase":"' + webhookPass + '","ticker":"' + syminfo.ticker + '","action":"SELL","qty":' + str.tostring(qty) + ',"price":' + str.tostring(close) + ',"strategy":"RSI Mean Reversion"}', alert.freq_once_per_bar_close)
`,
    breakout: `//@version=5
strategy("Automated Multi-Stock Bot [Infinitron Pivot Breakout]", overlay=true, margin_long=100, margin_short=100)

// 1. High/Low Dynamic Channel
lookback = input.int(20, "Channel Lookback Period")
qty = input.int(1, "Trade Quantity")
webhookPass = input.string("${passphrase}", "Secret Passphrase")

highBand = ta.highest(high[1], lookback)
lowBand  = ta.lowest(low[1], lookback)

plot(highBand, "Upper Resistance", color=color.blue, linewidth=1)
plot(lowBand, "Lower Support", color=color.orange, linewidth=1)

breakoutLong  = ta.crossover(close, highBand)
breakoutShort = ta.crossunder(close, lowBand)

if (breakoutLong)
    strategy.entry("Breakout_Long", strategy.long, qty=qty)
    alert('{"passphrase":"' + webhookPass + '","ticker":"' + syminfo.ticker + '","action":"BUY","qty":' + str.tostring(qty) + ',"price":' + str.tostring(close) + ',"strategy":"Infinitron Breakout"}', alert.freq_once_per_bar_close)

if (breakoutShort)
    strategy.entry("Breakout_Short", strategy.short, qty=qty)
    alert('{"passphrase":"' + webhookPass + '","ticker":"' + syminfo.ticker + '","action":"SELL","qty":' + str.tostring(qty) + ',"price":' + str.tostring(close) + ',"strategy":"Infinitron Breakout"}', alert.freq_once_per_bar_close)
`
  };

  // Test Webhook execution
  const handleTestWebhook = async () => {
    setIsTesting(true);
    setTestResult(null);

    try {
      const payload = {
        passphrase,
        ticker: testTicker,
        action: testAction,
        qty: testQty,
        type: 'MARKET',
        comment: 'Manual Webhook Test Triggered from UI'
      };

      const res = await fetch('/api/webhook/tradingview', {
        method: 'POST',
        headers: {
          'Content-Type': 'application/json'
        },
        body: JSON.stringify(payload)
      });

      const data = await res.json();
      setTestResult({
        status: res.status,
        ok: res.ok,
        data
      });
      fetchEvents();
    } catch (e: any) {
      setTestResult({
        status: 500,
        ok: false,
        data: { error: e.message }
      });
    } finally {
      setIsTesting(false);
    }
  };

  return (
    <div className="fixed inset-0 z-50 flex items-center justify-center p-4 bg-black/70 backdrop-blur-xs animate-in fade-in duration-200">
      <div className="relative w-full max-w-4xl max-h-[90vh] bg-panel-bg border border-panel-border rounded-2xl shadow-2xl flex flex-col overflow-hidden text-panel-heading">
        
        {/* 1. Modal Top Header */}
        <div className="flex items-center justify-between px-6 py-4 border-b border-panel-border bg-panel-inner-bg">
          <div className="flex items-center gap-2.5">
            <div className="p-2 rounded-xl bg-indigo-500/15 text-indigo-400 border border-indigo-500/30">
              <Radio size={20} className="animate-pulse text-indigo-400" />
            </div>
            <div>
              <h2 className="text-base font-bold flex items-center gap-2">
                TradingView Webhook & Pine Script Bridge
                <span className="text-[10px] font-mono px-2 py-0.5 rounded-full bg-emerald-500/10 text-emerald-400 border border-emerald-500/25 uppercase font-semibold">
                  v2.0 Active
                </span>
              </h2>
              <p className="text-xs text-panel-subtext">
                Forward real-time alerts from TradingView charts directly into Alpaca Live/Paper broker execution.
              </p>
            </div>
          </div>

          <button
            type="button"
            onClick={onClose}
            className="p-1.5 rounded-lg bg-panel-bg hover:bg-panel-border text-panel-subtext hover:text-panel-heading border border-panel-border transition cursor-pointer"
          >
            <X size={18} />
          </button>
        </div>

        {/* 2. Navigation Tabs */}
        <div className="flex items-center gap-1 px-6 py-2.5 border-b border-panel-border bg-panel-bg text-xs">
          {[
            { id: 'guide', label: '📖 Step-by-Step Guide', icon: Code2 },
            { id: 'pinescript', label: '💻 Pine Script Code Generator', icon: Terminal },
            { id: 'tester', label: '⚡ Live Webhook Simulator', icon: Send },
            { id: 'activity', label: `📋 Incoming Alert Blotter (${recentEvents.length})`, icon: History },
          ].map((tab) => {
            const Icon = tab.icon;
            const isCurrent = activeTab === tab.id;
            return (
              <button
                key={tab.id}
                type="button"
                onClick={() => setActiveTab(tab.id as any)}
                className={`flex items-center gap-1.5 px-3 py-1.5 rounded-lg font-semibold transition cursor-pointer ${
                  isCurrent
                    ? 'bg-indigo-600 text-white shadow-sm shadow-indigo-950/40'
                    : 'text-panel-subtext hover:text-panel-heading hover:bg-panel-inner-bg'
                }`}
              >
                <Icon size={14} />
                <span>{tab.label}</span>
              </button>
            );
          })}
        </div>

        {/* 3. Modal Body Content */}
        <div className="flex-1 overflow-y-auto p-6 space-y-6">

          {/* TAB 1: GUIDE */}
          {activeTab === 'guide' && (
            <div className="space-y-6">
              {/* Architecture Graphic */}
              <div className="grid grid-cols-1 md:grid-cols-3 gap-3">
                <div className="p-4 rounded-xl bg-panel-inner-bg border border-panel-border space-y-2">
                  <div className="flex items-center gap-2 text-indigo-400 font-bold text-xs uppercase font-mono">
                    <span className="w-5 h-5 rounded-full bg-indigo-500/20 flex items-center justify-center text-[10px]">1</span>
                    TradingView Pine Alert
                  </div>
                  <p className="text-xs text-panel-subtext leading-relaxed">
                    Indicator or Strategy triggers a condition (e.g. EMA cross, RSI oversold) and sends an HTTP POST.
                  </p>
                </div>

                <div className="p-4 rounded-xl bg-panel-inner-bg border border-panel-border space-y-2">
                  <div className="flex items-center gap-2 text-indigo-400 font-bold text-xs uppercase font-mono">
                    <span className="w-5 h-5 rounded-full bg-indigo-500/20 flex items-center justify-center text-[10px]">2</span>
                    Algo Server Webhook
                  </div>
                  <p className="text-xs text-panel-subtext leading-relaxed">
                    <code>/api/webhook/tradingview</code> verifies passphrase, validates JSON payload, and formats order parameters.
                  </p>
                </div>

                <div className="p-4 rounded-xl bg-panel-inner-bg border border-panel-border space-y-2">
                  <div className="flex items-center gap-2 text-emerald-400 font-bold text-xs uppercase font-mono">
                    <span className="w-5 h-5 rounded-full bg-emerald-500/20 flex items-center justify-center text-[10px]">3</span>
                    Alpaca Exchange Execution
                  </div>
                  <p className="text-xs text-panel-subtext leading-relaxed">
                    Order is routed to Alpaca Paper or Live market in ~8ms with institutional slippage controls.
                  </p>
                </div>
              </div>

              {/* Endpoint & Passphrase Configuration */}
              <div className="p-4 rounded-xl bg-panel-inner-bg border border-panel-border space-y-4">
                <h3 className="text-xs font-mono uppercase font-bold text-panel-heading flex items-center gap-2">
                  <ShieldCheck size={16} className="text-indigo-400" />
                  Your Webhook Bridge Credentials
                </h3>

                <div className="space-y-3">
                  <div>
                    <label className="text-[11px] font-mono text-panel-subtext uppercase font-semibold block mb-1">
                      1. Webhook Endpoint URL (Paste into TradingView Alert dialog):
                    </label>
                    <div className="flex items-center gap-2">
                      <input
                        type="text"
                        readOnly
                        value={webhookUrl}
                        className="flex-1 bg-panel-bg border border-panel-border rounded-lg px-3 py-2 text-xs font-mono text-indigo-400 select-all"
                      />
                      <button
                        type="button"
                        onClick={() => copyToClipboard(webhookUrl, 'webhook-url')}
                        className="flex items-center gap-1.5 px-3 py-2 rounded-lg bg-indigo-600 hover:bg-indigo-500 text-white text-xs font-bold transition cursor-pointer"
                      >
                        {copiedKey === 'webhook-url' ? <Check size={14} /> : <Copy size={14} />}
                        <span>{copiedKey === 'webhook-url' ? 'Copied!' : 'Copy URL'}</span>
                      </button>
                    </div>
                  </div>

                  <div>
                    <label className="text-[11px] font-mono text-panel-subtext uppercase font-semibold block mb-1">
                      2. Secret Passphrase (Authenticates incoming TradingView webhooks):
                    </label>
                    <div className="flex items-center gap-2">
                      <input
                        type="text"
                        value={passphrase}
                        onChange={(e) => setPassphrase(e.target.value)}
                        placeholder="Enter custom passphrase..."
                        className="flex-1 bg-panel-bg border border-panel-border rounded-lg px-3 py-2 text-xs font-mono text-panel-heading"
                      />
                      <button
                        type="button"
                        onClick={() => copyToClipboard(passphrase, 'passphrase')}
                        className="flex items-center gap-1.5 px-3 py-2 rounded-lg bg-panel-bg hover:bg-panel-border text-panel-heading border border-panel-border text-xs font-semibold transition cursor-pointer"
                      >
                        {copiedKey === 'passphrase' ? <Check size={14} /> : <Copy size={14} />}
                        <span>Copy</span>
                      </button>
                    </div>
                  </div>
                </div>
              </div>

              {/* TradingView Alert Dialog Setup Instructions */}
              <div className="p-4 rounded-xl bg-panel-inner-bg border border-panel-border space-y-3">
                <h3 className="text-xs font-mono uppercase font-bold text-panel-heading">
                  3. How to Set Up the Alert on TradingView
                </h3>
                <ol className="text-xs text-panel-subtext space-y-2 list-decimal list-inside leading-relaxed">
                  <li>Open your chart on <a href="https://www.tradingview.com" target="_blank" rel="noreferrer" className="text-indigo-400 hover:underline">TradingView.com</a>.</li>
                  <li>Click the <strong>Alarm Icon (Alt+A)</strong> on the top bar to create a new alert.</li>
                  <li>In the <strong>Notifications</strong> tab, check the <strong>Webhook URL</strong> checkbox and paste the URL from above.</li>
                  <li>In the <strong>Message</strong> box, paste the JSON alert template below.</li>
                </ol>

                <div className="mt-2">
                  <div className="flex items-center justify-between mb-1">
                    <span className="text-[10px] font-mono text-panel-subtext uppercase font-bold">
                      Alert Message JSON Template:
                    </span>
                    <button
                      type="button"
                      onClick={() => copyToClipboard(alertJsonPayload, 'json-payload')}
                      className="text-[11px] font-mono text-indigo-400 hover:text-indigo-300 flex items-center gap-1 cursor-pointer"
                    >
                      {copiedKey === 'json-payload' ? <Check size={12} /> : <Copy size={12} />}
                      <span>{copiedKey === 'json-payload' ? 'Copied' : 'Copy JSON'}</span>
                    </button>
                  </div>
                  <pre className="p-3 bg-panel-bg border border-panel-border rounded-lg text-xs font-mono text-indigo-300 overflow-x-auto">
                    {alertJsonPayload}
                  </pre>
                </div>
              </div>
            </div>
          )}

          {/* TAB 2: PINE SCRIPT GENERATOR */}
          {activeTab === 'pinescript' && (
            <div className="space-y-4">
              <div className="flex items-center justify-between flex-wrap gap-2">
                <div className="flex items-center gap-1.5">
                  <span className="text-xs font-mono text-panel-subtext uppercase font-bold mr-1">Choose Strategy:</span>
                  {(['ema', 'rsi', 'breakout'] as const).map((strat) => (
                    <button
                      key={strat}
                      type="button"
                      onClick={() => setSelectedStrategy(strat)}
                      className={`px-3 py-1 rounded-lg text-xs font-mono font-bold transition cursor-pointer ${
                        selectedStrategy === strat
                          ? 'bg-indigo-600 text-white'
                          : 'bg-panel-inner-bg text-panel-subtext hover:text-panel-heading border border-panel-border'
                      }`}
                    >
                      {strat === 'ema' && 'EMA Ribbon Cross'}
                      {strat === 'rsi' && 'RSI Mean Reversion'}
                      {strat === 'breakout' && 'Infinitron Breakout'}
                    </button>
                  ))}
                </div>

                <button
                  type="button"
                  onClick={() => copyToClipboard(pineScripts[selectedStrategy], 'pinescript-code')}
                  className="flex items-center gap-1.5 px-3 py-1.5 rounded-lg bg-indigo-600 hover:bg-indigo-500 text-white text-xs font-bold transition cursor-pointer"
                >
                  {copiedKey === 'pinescript-code' ? <Check size={14} /> : <Copy size={14} />}
                  <span>{copiedKey === 'pinescript-code' ? 'Copied to Clipboard!' : 'Copy Pine Script'}</span>
                </button>
              </div>

              <div className="p-3 bg-indigo-500/10 border border-indigo-500/20 rounded-xl text-xs text-indigo-300">
                💡 <strong>Instructions:</strong> Open TradingView &rarr; Click <strong>Pine Editor</strong> at the bottom &rarr; Paste this code &rarr; Click <strong>Add to chart</strong> &rarr; Click <strong>Create Alert</strong> on the strategy!
              </div>

              <pre className="p-4 bg-panel-inner-bg border border-panel-border rounded-xl text-xs font-mono text-panel-heading overflow-x-auto max-h-[420px] leading-relaxed">
                {pineScripts[selectedStrategy]}
              </pre>
            </div>
          )}

          {/* TAB 3: LIVE WEBHOOK TESTER */}
          {activeTab === 'tester' && (
            <div className="space-y-5">
              <div className="p-4 rounded-xl bg-panel-inner-bg border border-panel-border space-y-4">
                <div className="flex items-center justify-between">
                  <h3 className="text-xs font-mono uppercase font-bold text-panel-heading flex items-center gap-2">
                    <Zap size={16} className="text-amber-400" />
                    Simulate Incoming TradingView Alert Ping
                  </h3>
                  <span className="text-[10px] font-mono text-panel-subtext">
                    Target: <code>/api/webhook/tradingview</code>
                  </span>
                </div>

                <div className="grid grid-cols-1 sm:grid-cols-3 gap-3">
                  <div>
                    <label className="text-[10px] font-mono text-panel-subtext uppercase block mb-1">Ticker:</label>
                    <input
                      type="text"
                      value={testTicker}
                      onChange={(e) => setTestTicker(e.target.value.toUpperCase())}
                      className="w-full bg-panel-bg border border-panel-border rounded-lg px-3 py-1.5 text-xs font-mono font-bold"
                    />
                  </div>

                  <div>
                    <label className="text-[10px] font-mono text-panel-subtext uppercase block mb-1">Action:</label>
                    <div className="grid grid-cols-2 gap-1 bg-panel-bg p-1 rounded-lg border border-panel-border">
                      <button
                        type="button"
                        onClick={() => setTestAction('BUY')}
                        className={`py-1 rounded text-xs font-bold transition cursor-pointer ${
                          testAction === 'BUY' ? 'bg-emerald-600 text-white' : 'text-panel-subtext hover:text-panel-heading'
                        }`}
                      >
                        BUY
                      </button>
                      <button
                        type="button"
                        onClick={() => setTestAction('SELL')}
                        className={`py-1 rounded text-xs font-bold transition cursor-pointer ${
                          testAction === 'SELL' ? 'bg-rose-600 text-white' : 'text-panel-subtext hover:text-panel-heading'
                        }`}
                      >
                        SELL
                      </button>
                    </div>
                  </div>

                  <div>
                    <label className="text-[10px] font-mono text-panel-subtext uppercase block mb-1">Quantity:</label>
                    <input
                      type="number"
                      min={1}
                      value={testQty}
                      onChange={(e) => setTestQty(Math.max(1, parseInt(e.target.value) || 1))}
                      className="w-full bg-panel-bg border border-panel-border rounded-lg px-3 py-1.5 text-xs font-mono font-bold"
                    />
                  </div>
                </div>

                <div className="flex items-center justify-between pt-2 border-t border-panel-border">
                  <span className="text-xs text-panel-subtext">
                    Broker Mode: <strong className={isBrokerLive ? 'text-amber-400' : 'text-emerald-400'}>
                      {isBrokerLive ? 'Live Capital' : 'Alpaca Paper / Sandbox'}
                    </strong>
                  </span>

                  <button
                    type="button"
                    disabled={isTesting}
                    onClick={handleTestWebhook}
                    className="flex items-center gap-1.5 px-4 py-2 rounded-lg bg-indigo-600 hover:bg-indigo-500 text-white text-xs font-bold transition disabled:opacity-50 cursor-pointer shadow-sm shadow-indigo-950/40"
                  >
                    {isTesting ? <RefreshCw className="animate-spin" size={14} /> : <Send size={14} />}
                    <span>{isTesting ? 'Sending Webhook...' : 'Fire Test Alert Webhook'}</span>
                  </button>
                </div>
              </div>

              {/* Test Response Output */}
              {testResult && (
                <div className={`p-4 rounded-xl border space-y-2 font-mono text-xs ${
                  testResult.ok ? 'bg-emerald-950/20 border-emerald-500/30' : 'bg-rose-950/20 border-rose-500/30'
                }`}>
                  <div className="flex items-center justify-between">
                    <span className="font-bold uppercase flex items-center gap-1.5">
                      {testResult.ok ? <Check size={16} className="text-emerald-400" /> : <AlertCircle size={16} className="text-rose-400" />}
                      HTTP {testResult.status} &bull; {testResult.ok ? 'Webhook Processed Successfully' : 'Webhook Failed'}
                    </span>
                    <span className="text-[10px] text-panel-subtext">
                      {new Date().toLocaleTimeString()}
                    </span>
                  </div>
                  <pre className="p-3 bg-panel-bg rounded-lg overflow-x-auto text-panel-heading text-[11px]">
                    {JSON.stringify(testResult.data, null, 2)}
                  </pre>
                </div>
              )}
            </div>
          )}

          {/* TAB 4: RECENT ALERT ACTIVITY */}
          {activeTab === 'activity' && (
            <div className="space-y-4">
              <div className="flex items-center justify-between">
                <span className="text-xs font-mono text-panel-subtext uppercase font-bold">
                  Recent Incoming Alerts from TradingView ({recentEvents.length})
                </span>
                <button
                  type="button"
                  onClick={fetchEvents}
                  disabled={isLoadingEvents}
                  className="flex items-center gap-1 px-2.5 py-1 rounded bg-panel-inner-bg hover:bg-panel-border border border-panel-border text-xs font-mono text-panel-subtext hover:text-panel-heading transition cursor-pointer"
                >
                  <RefreshCw size={12} className={isLoadingEvents ? 'animate-spin' : ''} />
                  <span>Refresh</span>
                </button>
              </div>

              {recentEvents.length === 0 ? (
                <div className="p-8 text-center text-panel-subtext font-mono text-xs bg-panel-inner-bg rounded-xl border border-panel-border">
                  No TradingView webhooks received yet. Use the <strong>Live Webhook Simulator</strong> tab to send your first test alert!
                </div>
              ) : (
                <div className="space-y-2">
                  {recentEvents.map((evt, idx) => (
                    <div
                      key={evt.id || idx}
                      className="p-3 bg-panel-inner-bg border border-panel-border rounded-xl flex items-center justify-between gap-3 text-xs font-mono"
                    >
                      <div className="flex items-center gap-3">
                        <span className={`px-2 py-0.5 rounded font-bold uppercase text-[10px] ${
                          evt.action === 'BUY' ? 'bg-emerald-500/10 text-emerald-400 border border-emerald-500/20' : 'bg-rose-500/10 text-rose-400 border border-rose-500/20'
                        }`}>
                          {evt.action}
                        </span>
                        <div>
                          <strong className="text-panel-heading">{evt.ticker}</strong>
                          <span className="text-panel-subtext ml-2">Qty: {evt.qty}</span>
                          {evt.strategy && <span className="text-indigo-400 ml-2">[{evt.strategy}]</span>}
                        </div>
                      </div>

                      <div className="flex items-center gap-3">
                        <span className="text-[10px] text-panel-subtext">
                          {new Date(evt.timestamp).toLocaleTimeString()}
                        </span>
                        <span className={`text-[10px] px-2 py-0.5 rounded uppercase font-semibold ${
                          evt.status === 'EXECUTED_BROKER' ? 'bg-indigo-500/15 text-indigo-400' : 'bg-panel-bg text-panel-subtext'
                        }`}>
                          {evt.status}
                        </span>
                      </div>
                    </div>
                  ))}
                </div>
              )}
            </div>
          )}

        </div>

        {/* 4. Footer */}
        <div className="flex items-center justify-between px-6 py-3 border-t border-panel-border bg-panel-inner-bg text-xs">
          <div className="flex items-center gap-2 text-panel-subtext text-[11px]">
            <Sparkles size={13} className="text-indigo-400" />
            <span>Alpaca order latency: ~8-25ms &bull; Zero polling needed</span>
          </div>

          <button
            type="button"
            onClick={onClose}
            className="px-4 py-1.5 rounded-lg bg-panel-bg hover:bg-panel-border text-panel-heading border border-panel-border text-xs font-semibold transition cursor-pointer"
          >
            Close Bridge Desk
          </button>
        </div>

      </div>
    </div>
  );
};

export default TradingViewWebhookModal;
