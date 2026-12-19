import React, { useEffect, useRef, useState } from 'react';
import { 
  Activity, 
  ExternalLink, 
  Maximize2, 
  Minimize2, 
  Sliders, 
  Radio, 
  Zap, 
  Layers, 
  Check, 
  Sparkles,
  RefreshCw,
  TrendingUp,
  ShieldCheck,
  Compass
} from 'lucide-react';

interface TradingViewChartProps {
  ticker: string;
  theme: 'light' | 'dark';
  timeframe?: string;
  onOpenWebhookModal?: () => void;
  onSelectTicker?: (ticker: string) => void;
}

/**
 * Maps application ticker format to official TradingView symbol format
 * e.g. SPY -> AMEX:SPY, AAPL -> NASDAQ:AAPL, BTC_USD -> COINBASE:BTCUSD
 */
export function getTradingViewSymbol(ticker: string): string {
  const t = (ticker || 'AAPL').toUpperCase().trim();
  const symbolMap: Record<string, string> = {
    // Indexes / Major ETFs
    SPY: 'AMEX:SPY',
    QQQ: 'NASDAQ:QQQ',
    DIA: 'AMEX:DIA',
    IWM: 'AMEX:IWM',
    VTI: 'AMEX:VTI',
    VOO: 'AMEX:VOO',
    TLT: 'NASDAQ:TLT',
    GLD: 'AMEX:GLD',
    SLV: 'AMEX:SLV',
    USO: 'AMEX:USO',

    // Mega Cap Tech & Equities
    AAPL: 'NASDAQ:AAPL',
    MSFT: 'NASDAQ:MSFT',
    NVDA: 'NASDAQ:NVDA',
    TSLA: 'NASDAQ:TSLA',
    AMZN: 'NASDAQ:AMZN',
    META: 'NASDAQ:META',
    GOOGL: 'NASDAQ:GOOGL',
    GOOG: 'NASDAQ:GOOG',
    COIN: 'NASDAQ:COIN',
    AMD: 'NASDAQ:AMD',
    INTC: 'NASDAQ:INTC',
    NFLX: 'NASDAQ:NFLX',
    BABA: 'NYSE:BABA',
    PLTR: 'NYSE:PLTR',

    // Crypto Pairs
    BTC_USD: 'COINBASE:BTCUSD',
    'BTC/USD': 'COINBASE:BTCUSD',
    BTCUSD: 'COINBASE:BTCUSD',
    ETH_USD: 'COINBASE:ETHUSD',
    'ETH/USD': 'COINBASE:ETHUSD',
    ETHUSD: 'COINBASE:ETHUSD',
    SOL_USD: 'COINBASE:SOLUSD',
    'SOL/USD': 'COINBASE:SOLUSD'
  };

  if (symbolMap[t]) return symbolMap[t];
  if (t.includes('BTC')) return 'COINBASE:BTCUSD';
  if (t.includes('ETH')) return 'COINBASE:ETHUSD';
  if (t.includes('SOL')) return 'COINBASE:SOLUSD';
  return `NASDAQ:${t}`;
}

/**
 * Maps app timeframe interval strings to TradingView interval format
 */
export function getTradingViewInterval(timeframe?: string): string {
  switch (timeframe) {
    case '1m': return '1';
    case '5m': return '5';
    case '15m': return '15';
    case '1h': return '60';
    case '1d': return 'D';
    default: return '5';
  }
}

export const POPULAR_CHIPS = [
  { ticker: 'SPY', name: 'S&P 500 ETF', type: 'ETF' },
  { ticker: 'QQQ', name: 'Nasdaq 100', type: 'ETF' },
  { ticker: 'AAPL', name: 'Apple Inc.', type: 'Stock' },
  { ticker: 'NVDA', name: 'NVIDIA Corp.', type: 'Stock' },
  { ticker: 'TSLA', name: 'Tesla Motors', type: 'Stock' },
  { ticker: 'BTC_USD', name: 'Bitcoin / USD', type: 'Crypto' },
  { ticker: 'ETH_USD', name: 'Ethereum / USD', type: 'Crypto' }
];

export const TradingViewChart: React.FC<TradingViewChartProps> = ({
  ticker,
  theme,
  timeframe = '5m',
  onOpenWebhookModal,
  onSelectTicker
}) => {
  const containerRef = useRef<HTMLDivElement>(null);
  const [isFullscreen, setIsFullscreen] = useState(false);
  const [chartLoaded, setChartLoaded] = useState(false);

  const tvSymbol = getTradingViewSymbol(ticker);
  const tvInterval = getTradingViewInterval(timeframe);

  useEffect(() => {
    setChartLoaded(false);
    if (!containerRef.current) return;

    // Reset container HTML to prevent multiple injected iframes
    containerRef.current.innerHTML = '';

    const widgetDiv = document.createElement('div');
    widgetDiv.className = 'tradingview-widget-container__widget';
    widgetDiv.style.height = '100%';
    widgetDiv.style.width = '100%';
    containerRef.current.appendChild(widgetDiv);

    const script = document.createElement('script');
    script.src = 'https://s3.tradingview.com/external-embedding/embed-widget-advanced-chart.js';
    script.type = 'text/javascript';
    script.async = true;

    const widgetConfig = {
      autosize: true,
      symbol: tvSymbol,
      interval: tvInterval,
      timezone: 'exchange',
      theme: theme === 'dark' ? 'dark' : 'light',
      style: '1', // Candlestick mode
      locale: 'en',
      enable_publishing: false,
      allow_symbol_change: true,
      hide_side_toolbar: false, // Enables full technical drawing tools (Fibonacci, Trendlines, Pitchforks)
      withdateranges: true,
      save_image: true,
      calendar: false,
      hide_top_toolbar: false,
      hide_legend: false,
      studies: [
        'STD;MACD',
        'STD;RSI',
        'STD;Bollinger_Bands'
      ],
      support_host: 'https://www.tradingview.com'
    };

    script.innerHTML = JSON.stringify(widgetConfig);

    script.onload = () => {
      setChartLoaded(true);
    };

    containerRef.current.appendChild(script);

    // Timeout safety fallback for loader state
    const timer = setTimeout(() => {
      setChartLoaded(true);
    }, 1200);

    return () => {
      clearTimeout(timer);
      if (containerRef.current) {
        containerRef.current.innerHTML = '';
      }
    };
  }, [tvSymbol, tvInterval, theme]);

  return (
    <div className={`flex flex-col bg-panel-bg border border-panel-border rounded-xl shadow-sm transition-all duration-200 overflow-hidden ${
      isFullscreen ? 'fixed inset-4 z-50 shadow-2xl ring-2 ring-indigo-500/50' : 'w-full'
    }`}>
      {/* 1. Header Toolbar */}
      <div className="flex flex-wrap items-center justify-between gap-3 px-4 py-3 bg-panel-inner-bg border-b border-panel-border text-xs">
        {/* Left: Ticker & Symbol Exchange Info */}
        <div className="flex items-center gap-2.5 flex-wrap">
          <div className="flex items-center gap-1.5 px-2.5 py-1 rounded-md bg-indigo-500/10 text-indigo-400 font-mono font-bold border border-indigo-500/20">
            <Activity size={14} className="text-indigo-400 animate-pulse" />
            <span className="uppercase tracking-wider">{tvSymbol}</span>
          </div>

          <span className="text-[11px] text-panel-subtext hidden sm:inline">
            Official TradingView Real-Time Engine (CBOE / NASDAQ / IEX Feed)
          </span>

          <span className="text-[10px] font-mono font-semibold px-2 py-0.5 rounded bg-emerald-500/10 text-emerald-400 border border-emerald-500/25 flex items-center gap-1">
            <span className="w-1.5 h-1.5 rounded-full bg-emerald-400 animate-ping inline-block" />
            LIVE FEED
          </span>
        </div>

        {/* Right: Quick Action Controls */}
        <div className="flex items-center gap-2">
          {onOpenWebhookModal && (
            <button
              type="button"
              onClick={onOpenWebhookModal}
              className="flex items-center gap-1.5 px-3 py-1 rounded-lg bg-indigo-600 hover:bg-indigo-500 text-white font-bold text-xs transition cursor-pointer shadow-sm shadow-indigo-950/40"
              title="Connect TradingView Alerts & Pine Script to Execute Live Trades"
            >
              <Radio size={13} className="text-white animate-pulse" />
              <span>Pine Script & Webhook Bridge</span>
            </button>
          )}

          <a
            href={`https://www.tradingview.com/chart/?symbol=${encodeURIComponent(tvSymbol)}`}
            target="_blank"
            rel="noopener noreferrer"
            className="flex items-center gap-1 px-2.5 py-1 rounded-lg bg-panel-bg hover:bg-panel-border text-panel-heading border border-panel-border transition cursor-pointer text-xs font-medium"
            title="Open in full TradingView browser workstation"
          >
            <span>TradingView.com</span>
            <ExternalLink size={12} className="text-panel-subtext" />
          </a>

          <button
            type="button"
            onClick={() => setIsFullscreen(!isFullscreen)}
            className="p-1.5 rounded-lg bg-panel-bg hover:bg-panel-border text-panel-subtext hover:text-panel-heading border border-panel-border transition cursor-pointer"
            title={isFullscreen ? 'Exit Fullscreen' : 'Expand Fullscreen'}
          >
            {isFullscreen ? <Minimize2 size={14} /> : <Maximize2 size={14} />}
          </button>
        </div>
      </div>

      {/* 2. Quick Symbol Switcher Chips */}
      {onSelectTicker && (
        <div className="flex items-center gap-1.5 px-4 py-2 bg-panel-bg/60 border-b border-panel-border overflow-x-auto scrollbar-none text-xs">
          <span className="text-[10px] font-mono text-panel-subtext uppercase font-bold mr-1 shrink-0">
            Quick Switch:
          </span>
          {POPULAR_CHIPS.map((chip) => {
            const isSelected = chip.ticker === ticker;
            return (
              <button
                key={chip.ticker}
                type="button"
                onClick={() => onSelectTicker(chip.ticker)}
                className={`flex items-center gap-1.5 px-2.5 py-1 rounded-md text-[11px] font-mono font-semibold transition shrink-0 cursor-pointer ${
                  isSelected
                    ? 'bg-indigo-600 text-white shadow-sm'
                    : 'bg-panel-inner-bg text-panel-subtext hover:text-panel-heading hover:bg-panel-border border border-panel-border/60'
                }`}
              >
                <span>{chip.ticker.replace('_', '/')}</span>
                <span className={`text-[9px] px-1 rounded uppercase font-sans ${
                  isSelected ? 'bg-indigo-700 text-indigo-100' : 'bg-panel-bg text-panel-subtext'
                }`}>
                  {chip.type}
                </span>
              </button>
            );
          })}
        </div>
      )}

      {/* 3. TradingView Embed Frame */}
      <div className="relative w-full" style={{ height: isFullscreen ? 'calc(100vh - 120px)' : '580px' }}>
        {!chartLoaded && (
          <div className="absolute inset-0 flex items-center justify-center bg-panel-bg/80 backdrop-blur-xs z-10 text-panel-subtext text-xs font-mono">
            <RefreshCw className="animate-spin mr-2 text-indigo-500" size={16} />
            INITIALIZING TRADINGVIEW ADVANCED CHART ENGINE...
          </div>
        )}
        <div 
          ref={containerRef} 
          className="tradingview-widget-container h-full w-full"
        />
      </div>

      {/* 4. Chart Footer Metadata */}
      <div className="flex flex-wrap items-center justify-between gap-2 px-4 py-2 bg-panel-inner-bg/80 border-t border-panel-border text-[10px] text-panel-subtext font-mono">
        <div className="flex items-center gap-3">
          <span>Resolution: <strong className="text-panel-heading">{timeframe}</strong></span>
          <span>Theme: <strong className="text-panel-heading uppercase">{theme}</strong></span>
          <span className="hidden sm:inline">Built-in: <strong>MACD, RSI, Bollinger Bands, Volume, Full Drawing Toolbar</strong></span>
        </div>
        <div className="flex items-center gap-1 text-indigo-400 font-semibold">
          <ShieldCheck size={12} />
          <span>Interactive Script Embed &bull; Zero Server Bandwidth Cost</span>
        </div>
      </div>
    </div>
  );
};

export default TradingViewChart;
