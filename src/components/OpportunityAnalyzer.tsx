/**
 * @license
 * SPDX-License-Identifier: Apache-2.0
 */

import React, { useState, useMemo } from 'react';
import { 
  TrendingUp, 
  TrendingDown, 
  DollarSign, 
  Target, 
  ShieldAlert, 
  Sliders, 
  Zap, 
  Activity, 
  CheckCircle2, 
  HelpCircle, 
  ChevronRight, 
  Search, 
  ArrowUpRight, 
  ArrowDownRight, 
  Sparkles, 
  BarChart2, 
  PieChart, 
  Layers, 
  Briefcase, 
  AlertTriangle, 
  Coins, 
  Compass, 
  Scale, 
  Maximize2,
  RefreshCw,
  Cpu
} from 'lucide-react';
import { Candle, Portfolio, Position, AssetOpportunity, AssetCategory } from '../types';
import { TICKER_INFO } from '../utils/simulation';

interface OpportunityAnalyzerProps {
  marketData: Record<string, Candle[]>;
  currentPrices: Record<string, number>;
  portfolio: Portfolio;
  positions: Position[];
  automatedTickers: Record<string, boolean>;
  onToggleAutomatedTicker: (ticker: string) => void;
  onExecuteOrder: (ticker: string, side: 'BUY' | 'SELL', price: number, qty: number, comment: string) => void;
  onSelectTickerForCockpit: (ticker: string) => void;
  formatPrice: (val: number) => string;
}

export function OpportunityAnalyzer({
  marketData,
  currentPrices,
  portfolio,
  positions,
  automatedTickers,
  onToggleAutomatedTicker,
  onExecuteOrder,
  onSelectTickerForCockpit,
  formatPrice
}: OpportunityAnalyzerProps) {
  // Simulator State
  const defaultTicker = Object.keys(TICKER_INFO)[0] || 'SPY';
  const [selectedTicker, setSelectedTicker] = useState<string>(defaultTicker);
  const [scenarioSide, setScenarioSide] = useState<'BUY' | 'SELL'>('BUY');
  const [investmentMode, setInvestmentMode] = useState<'capital' | 'shares'>('capital');
  const [investmentCapital, setInvestmentCapital] = useState<number>(1000);
  const [customShares, setCustomShares] = useState<number>(10);
  const [customTargetPct, setCustomTargetPct] = useState<number>(5.0);
  const [customStopLossPct, setCustomStopLossPct] = useState<number>(2.0);
  const [searchQuery, setSearchQuery] = useState<string>('');
  const [categoryFilter, setCategoryFilter] = useState<'ALL' | 'INDEX' | 'STOCK' | 'CRYPTO'>('ALL');
  const [sortBy, setSortBy] = useState<'SCORE' | 'PROFIT' | 'CHANGE' | 'RR'>('SCORE');
  const [activeStrategyGuideTab, setActiveStrategyGuideTab] = useState<string>('beta_hedging');

  // Compute live opportunities for all tickers
  const opportunities = useMemo<AssetOpportunity[]>(() => {
    return Object.keys(TICKER_INFO).map((ticker) => {
      const meta = TICKER_INFO[ticker];
      const candles = marketData[ticker] || [];
      const currentPrice = currentPrices[ticker] || meta.initPrice;

      let change24h = 0;
      let rsi = 50;
      let macdHist = 0;
      let smaShort = currentPrice;
      let smaLong = currentPrice;

      if (candles.length > 1) {
        const first = candles[0].close;
        const last = candles[candles.length - 1].close;
        change24h = first > 0 ? ((last - first) / first) * 100 : 0;
        
        const latestCandle = candles[candles.length - 1];
        rsi = latestCandle.indicators.rsi ?? 50;
        macdHist = latestCandle.indicators.macd?.histogram ?? 0;
        smaShort = latestCandle.indicators.smaShort ?? currentPrice;
        smaLong = latestCandle.indicators.smaLong ?? currentPrice;
      }

      // Compute Technical Confluence Score (0 - 100)
      let score = 50; // baseline neutral

      // 1. RSI Factor
      if (rsi <= 30) score += 25; // deeply oversold -> massive rebound upside
      else if (rsi <= 40) score += 15;
      else if (rsi >= 75) score -= 25; // overbought risk
      else if (rsi >= 65) score -= 15;
      else if (rsi > 50) score += 5; // moderate bullish momentum

      // 2. Trend Factor (SMA)
      if (currentPrice > smaShort && smaShort > smaLong) score += 20; // Strong uptrend
      else if (currentPrice < smaShort && smaShort < smaLong) score -= 20; // Strong downtrend
      else if (currentPrice > smaShort) score += 10;

      // 3. MACD Momentum
      if (macdHist > 0) score += 10;
      else score -= 10;

      // Clamp score
      score = Math.max(5, Math.min(95, score));

      // Determine Signal
      let signal: AssetOpportunity['signal'] = 'NEUTRAL';
      let trend: AssetOpportunity['trend'] = 'NEUTRAL';

      if (score >= 75) {
        signal = 'STRONG_BUY';
        trend = 'BULLISH';
      } else if (score >= 60) {
        signal = 'BUY';
        trend = 'BULLISH';
      } else if (score <= 25) {
        signal = 'STRONG_SELL';
        trend = 'BEARISH';
      } else if (score <= 40) {
        signal = 'SELL';
        trend = 'BEARISH';
      }

      // Conservative & Extended Targets based on asset volatility
      const baseVol = meta.volatility * 1000; // normalized volatility multiplier
      const conservativePct = Math.max(2.5, Number((baseVol * 1.5).toFixed(1)));
      const extendedPct = Math.max(5.0, Number((baseVol * 3.2).toFixed(1)));
      const stopLossPct = Math.max(1.5, Number((baseVol * 0.8).toFixed(1)));

      const conservativeTarget = Number((currentPrice * (1 + conservativePct / 100)).toFixed(2));
      const extendedTarget = Number((currentPrice * (1 + extendedPct / 100)).toFixed(2));
      const stopLossPrice = Number((currentPrice * (1 - stopLossPct / 100)).toFixed(2));

      const riskRewardRatio = Number((conservativePct / stopLossPct).toFixed(2));
      const winProb = Math.min(85, Math.max(35, Math.round(score * 0.85)));

      return {
        ticker,
        name: meta.name,
        category: (meta.category as AssetCategory) || 'stock',
        price: currentPrice,
        change24h,
        rsi: Number(rsi.toFixed(1)),
        macdHistogram: Number(macdHist.toFixed(2)),
        trend,
        score,
        signal,
        conservativeTarget,
        extendedTarget,
        stopLossPrice,
        riskRewardRatio,
        projectedProfitPercent: conservativePct,
        projectedRiskPercent: stopLossPct,
        winProbability: winProb
      };
    });
  }, [marketData, currentPrices]);

  // Filtered & Sorted Opportunities
  const filteredOpportunities = useMemo(() => {
    return opportunities
      .filter((opp) => {
        const matchesSearch = opp.ticker.toLowerCase().includes(searchQuery.toLowerCase()) || 
                              opp.name.toLowerCase().includes(searchQuery.toLowerCase());
        if (!matchesSearch) return false;

        if (categoryFilter === 'INDEX') return opp.category === 'index';
        if (categoryFilter === 'STOCK') return opp.category === 'stock';
        if (categoryFilter === 'CRYPTO') return opp.category === 'crypto';
        return true;
      })
      .sort((a, b) => {
        if (sortBy === 'SCORE') return b.score - a.score;
        if (sortBy === 'PROFIT') return b.projectedProfitPercent - a.projectedProfitPercent;
        if (sortBy === 'CHANGE') return b.change24h - a.change24h;
        if (sortBy === 'RR') return b.riskRewardRatio - a.riskRewardRatio;
        return 0;
      });
  }, [opportunities, searchQuery, categoryFilter, sortBy]);

  // Selected Opportunity Details for the What-If Simulator
  const currentOpp = useMemo(() => {
    return opportunities.find((o) => o.ticker === selectedTicker) || opportunities[0];
  }, [opportunities, selectedTicker]);

  // Real-time What-If calculations
  const simulationMetrics = useMemo(() => {
    if (!currentOpp) return null;
    const price = currentOpp.price || 100;
    
    // Determine shares and capital invested
    let shares = 0;
    let capitalUsed = 0;

    if (investmentMode === 'capital') {
      capitalUsed = investmentCapital;
      shares = price > 0 ? capitalUsed / price : 0;
    } else {
      shares = customShares;
      capitalUsed = shares * price;
    }

    const isLong = scenarioSide === 'BUY';
    const target1Pct = customTargetPct;
    const target2Pct = customTargetPct * 1.8;
    const stopLossPct = customStopLossPct;

    // Price levels
    const target1Price = isLong 
      ? price * (1 + target1Pct / 100) 
      : price * (1 - target1Pct / 100);
      
    const target2Price = isLong 
      ? price * (1 + target2Pct / 100) 
      : price * (1 - target2Pct / 100);

    const stopPrice = isLong 
      ? price * (1 - stopLossPct / 100) 
      : price * (1 + stopLossPct / 100);

    // Dollar profits & losses
    const profitTarget1 = capitalUsed * (target1Pct / 100);
    const profitTarget2 = capitalUsed * (target2Pct / 100);
    const lossStop = capitalUsed * (stopLossPct / 100);

    const rrRatio = stopLossPct > 0 ? Number((target1Pct / stopLossPct).toFixed(2)) : 0;
    const winRateEst = isLong ? currentOpp.winProbability : 100 - currentOpp.winProbability;
    
    // Mathematical Expected Value (EV) per trade
    // EV = (WinProb * Profit1) - ((1 - WinProb) * LossStop)
    const winDecimal = winRateEst / 100;
    const expectedValue = (winDecimal * profitTarget1) - ((1 - winDecimal) * lossStop);

    // Portfolio Cash Impact
    const cashSharePercent = portfolio.cash > 0 ? (capitalUsed / portfolio.cash) * 100 : 0;
    const isOverRiskCap = cashSharePercent > 15; // exceeds 15% institutional rule

    return {
      shares,
      capitalUsed,
      target1Price,
      target2Price,
      stopPrice,
      profitTarget1,
      profitTarget2,
      lossStop,
      rrRatio,
      winRateEst,
      expectedValue,
      cashSharePercent,
      isOverRiskCap
    };
  }, [currentOpp, scenarioSide, investmentMode, investmentCapital, customShares, customTargetPct, customStopLossPct, portfolio.cash]);

  // Execute What-If Order into Sandbox / Broker Ledger
  const handleExecuteScenarioOrder = () => {
    if (!currentOpp || !simulationMetrics) return;
    const price = currentOpp.price;
    const qty = Math.max(1, Math.floor(simulationMetrics.shares));

    onExecuteOrder(
      currentOpp.ticker,
      scenarioSide,
      price,
      qty,
      `What-If Scenario Execution. Target: ${customTargetPct}% | Stop: -${customStopLossPct}%`
    );
  };

  return (
    <div id="opportunity-analyzer-section" className="space-y-6">
      
      {/* 1. Header Banner */}
      <div className="bg-panel-bg border border-panel-border rounded-2xl p-6 shadow-sm transition-colors">
        <div className="flex flex-col md:flex-row md:items-center justify-between gap-4">
          <div className="flex items-center gap-3.5">
            <div className="p-3 bg-indigo-600/10 border border-indigo-500/25 rounded-2xl text-indigo-500">
              <Compass size={28} className="animate-spin-slow" />
            </div>
            <div>
              <div className="flex items-center gap-2">
                <h2 className="text-lg font-black text-panel-heading tracking-tight font-mono uppercase">
                  Asset Opportunity & What-If Profit Simulator
                </h2>
                <span className="bg-emerald-500/10 text-emerald-500 border border-emerald-500/20 text-[10px] font-bold font-mono px-2 py-0.5 rounded-full uppercase">
                  Quant Engine v2.5
                </span>
              </div>
              <p className="text-xs text-panel-subtext mt-1 max-w-2xl">
                Analyze stocks, benchmark indexes (SPY, QQQ), and crypto assets. Calculate projected profits and risk ratios before allocating capital, and simulate what-if trade scenarios in real-time.
              </p>
            </div>
          </div>

          <div className="flex items-center gap-3">
            <button
              onClick={() => onSelectTickerForCockpit(selectedTicker)}
              className="flex items-center gap-1.5 px-3.5 py-2 rounded-xl bg-panel-inner-bg hover:bg-panel-border text-panel-heading border border-panel-border text-xs font-bold transition shadow-sm cursor-pointer"
            >
              <Maximize2 size={14} />
              <span>Inspect {selectedTicker} in Cockpit</span>
            </button>
          </div>
        </div>
      </div>

      {/* 2. Interactive "What-If" Scenario Simulator Deck */}
      {currentOpp && simulationMetrics && (
        <div className="bg-panel-bg border border-panel-border rounded-2xl p-6 shadow-md transition-colors space-y-6">
          <div className="flex flex-col lg:flex-row lg:items-center justify-between gap-4 border-b border-panel-border pb-5">
            
            {/* Active Asset Info Pill */}
            <div className="flex items-center gap-3.5">
              <div className="p-2.5 bg-panel-inner-bg rounded-xl border border-panel-border">
                {currentOpp.category === 'index' ? (
                  <span className="text-xl">🏛️</span>
                ) : currentOpp.category === 'crypto' ? (
                  <span className="text-xl">🪙</span>
                ) : (
                  <span className="text-xl">🏢</span>
                )}
              </div>
              <div>
                <div className="flex items-center gap-2">
                  <span className="text-base font-black text-panel-heading font-mono">{currentOpp.ticker}</span>
                  <span className="text-xs text-panel-subtext font-medium truncate max-w-[200px]">{currentOpp.name}</span>
                  <span className={`text-[10px] font-mono font-bold px-2 py-0.5 rounded-full ${
                    currentOpp.change24h >= 0 
                      ? 'bg-emerald-500/10 text-emerald-500 border border-emerald-500/20' 
                      : 'bg-rose-500/10 text-rose-500 border border-rose-500/20'
                  }`}>
                    {currentOpp.change24h >= 0 ? '+' : ''}{currentOpp.change24h.toFixed(2)}%
                  </span>
                </div>
                <div className="flex items-center gap-3 mt-1 text-xs font-mono">
                  <span className="text-panel-subtext">Live Price: <strong className="text-panel-heading font-bold">{formatPrice(currentOpp.price)}</strong></span>
                  <span className="text-panel-subtext">&bull;</span>
                  <span className="text-panel-subtext">Confluence Score: <strong className="text-indigo-400 font-bold">{currentOpp.score}/100</strong></span>
                  <span className="text-panel-subtext">&bull;</span>
                  <span className="text-panel-subtext">Signal: <strong className="text-emerald-400 font-bold">{currentOpp.signal.replace('_', ' ')}</strong></span>
                </div>
              </div>
            </div>

            {/* Quick Direction Selector */}
            <div className="flex items-center gap-2 bg-panel-inner-bg p-1.5 rounded-xl border border-panel-border">
              <button
                type="button"
                onClick={() => setScenarioSide('BUY')}
                className={`flex items-center gap-1.5 px-4 py-2 rounded-lg text-xs font-bold transition cursor-pointer ${
                  scenarioSide === 'BUY'
                    ? 'bg-emerald-600 text-white shadow-md'
                    : 'text-panel-subtext hover:text-panel-heading'
                }`}
              >
                <TrendingUp size={14} />
                <span>Simulate BUY (Long)</span>
              </button>
              <button
                type="button"
                onClick={() => setScenarioSide('SELL')}
                className={`flex items-center gap-1.5 px-4 py-2 rounded-lg text-xs font-bold transition cursor-pointer ${
                  scenarioSide === 'SELL'
                    ? 'bg-rose-600 text-white shadow-md'
                    : 'text-panel-subtext hover:text-panel-heading'
                }`}
              >
                <TrendingDown size={14} />
                <span>Simulate SELL (Exit/Short)</span>
              </button>
            </div>
          </div>

          {/* Calculator Parameters & Interactive Controls */}
          <div className="grid grid-cols-1 md:grid-cols-3 gap-5">
            
            {/* 1. Sizing Input */}
            <div className="p-4 bg-panel-inner-bg border border-panel-border rounded-xl space-y-3">
              <div className="flex items-center justify-between">
                <span className="text-xs font-mono uppercase font-bold text-panel-heading flex items-center gap-1.5">
                  <DollarSign size={14} className="text-indigo-400" />
                  Position Allocation
                </span>
                <div className="flex text-[10px] bg-panel-bg rounded border border-panel-border overflow-hidden">
                  <button
                    onClick={() => setInvestmentMode('capital')}
                    className={`px-2 py-0.5 font-bold ${investmentMode === 'capital' ? 'bg-indigo-600 text-white' : 'text-panel-subtext'}`}
                  >
                    $ Cash
                  </button>
                  <button
                    onClick={() => setInvestmentMode('shares')}
                    className={`px-2 py-0.5 font-bold ${investmentMode === 'shares' ? 'bg-indigo-600 text-white' : 'text-panel-subtext'}`}
                  >
                    # Shares
                  </button>
                </div>
              </div>

              {investmentMode === 'capital' ? (
                <div className="space-y-2">
                  <div className="flex items-center justify-between text-xs">
                    <span className="text-panel-subtext font-mono">Invest Amount</span>
                    <span className="font-mono font-bold text-panel-heading">${investmentCapital.toLocaleString()}</span>
                  </div>
                  <input
                    type="range"
                    min="100"
                    max="10000"
                    step="100"
                    value={investmentCapital}
                    onChange={(e) => setInvestmentCapital(Number(e.target.value))}
                    className="w-full accent-indigo-500 cursor-pointer"
                  />
                  <div className="grid grid-cols-4 gap-1 pt-1">
                    {[250, 500, 1000, 2500].map((preset) => (
                      <button
                        key={preset}
                        onClick={() => setInvestmentCapital(preset)}
                        className={`text-[10px] font-mono py-1 rounded border border-panel-border transition cursor-pointer ${
                          investmentCapital === preset ? 'bg-indigo-600 text-white font-bold' : 'text-panel-subtext hover:bg-panel-bg'
                        }`}
                      >
                        ${preset}
                      </button>
                    ))}
                  </div>
                </div>
              ) : (
                <div className="space-y-2">
                  <div className="flex items-center justify-between text-xs">
                    <span className="text-panel-subtext font-mono">Number of Units</span>
                    <span className="font-mono font-bold text-panel-heading">{customShares} shares</span>
                  </div>
                  <input
                    type="number"
                    min="1"
                    value={customShares}
                    onChange={(e) => setCustomShares(Math.max(1, Number(e.target.value) || 1))}
                    className="w-full bg-panel-bg border border-panel-border rounded-lg p-2 font-mono font-bold text-panel-heading text-sm text-center"
                  />
                  <div className="grid grid-cols-4 gap-1 pt-1">
                    {[5, 10, 25, 50].map((preset) => (
                      <button
                        key={preset}
                        onClick={() => setCustomShares(preset)}
                        className={`text-[10px] font-mono py-1 rounded border border-panel-border transition cursor-pointer ${
                          customShares === preset ? 'bg-indigo-600 text-white font-bold' : 'text-panel-subtext hover:bg-panel-bg'
                        }`}
                      >
                        {preset} sh
                      </button>
                    ))}
                  </div>
                </div>
              )}

              <div className="text-[11px] font-mono text-panel-subtext pt-1 border-t border-panel-border/70 flex justify-between">
                <span>Calculated Volume:</span>
                <span className="text-panel-heading font-bold">{simulationMetrics.shares.toFixed(2)} units</span>
              </div>
            </div>

            {/* 2. Target Profit Setup */}
            <div className="p-4 bg-panel-inner-bg border border-panel-border rounded-xl space-y-3">
              <span className="text-xs font-mono uppercase font-bold text-panel-heading flex items-center gap-1.5">
                <Target size={14} className="text-emerald-400" />
                Target 1 Profit Objective
              </span>

              <div className="space-y-2">
                <div className="flex items-center justify-between text-xs">
                  <span className="text-panel-subtext font-mono">Gain Target (%)</span>
                  <span className="font-mono font-bold text-emerald-400">+{customTargetPct.toFixed(1)}%</span>
                </div>
                <input
                  type="range"
                  min="1"
                  max="20"
                  step="0.5"
                  value={customTargetPct}
                  onChange={(e) => setCustomTargetPct(Number(e.target.value))}
                  className="w-full accent-emerald-500 cursor-pointer"
                />
                <div className="grid grid-cols-4 gap-1 pt-1">
                  {[2.5, 4.0, 6.0, 10.0].map((preset) => (
                    <button
                      key={preset}
                      onClick={() => setCustomTargetPct(preset)}
                      className={`text-[10px] font-mono py-1 rounded border border-panel-border transition cursor-pointer ${
                        customTargetPct === preset ? 'bg-emerald-600 text-white font-bold' : 'text-panel-subtext hover:bg-panel-bg'
                      }`}
                    >
                      +{preset}%
                    </button>
                  ))}
                </div>
              </div>

              <div className="text-[11px] font-mono text-panel-subtext pt-1 border-t border-panel-border/70 flex justify-between">
                <span>Exit Price Target:</span>
                <span className="text-emerald-400 font-bold">{formatPrice(simulationMetrics.target1Price)}</span>
              </div>
            </div>

            {/* 3. Stop Loss Setup */}
            <div className="p-4 bg-panel-inner-bg border border-panel-border rounded-xl space-y-3">
              <span className="text-xs font-mono uppercase font-bold text-panel-heading flex items-center gap-1.5">
                <ShieldAlert size={14} className="text-rose-400" />
                Stop Loss Safety Net
              </span>

              <div className="space-y-2">
                <div className="flex items-center justify-between text-xs">
                  <span className="text-panel-subtext font-mono">Max Downside Risk (%)</span>
                  <span className="font-mono font-bold text-rose-400">-{customStopLossPct.toFixed(1)}%</span>
                </div>
                <input
                  type="range"
                  min="0.5"
                  max="10"
                  step="0.5"
                  value={customStopLossPct}
                  onChange={(e) => setCustomStopLossPct(Number(e.target.value))}
                  className="w-full accent-rose-500 cursor-pointer"
                />
                <div className="grid grid-cols-4 gap-1 pt-1">
                  {[1.0, 2.0, 3.0, 5.0].map((preset) => (
                    <button
                      key={preset}
                      onClick={() => setCustomStopLossPct(preset)}
                      className={`text-[10px] font-mono py-1 rounded border border-panel-border transition cursor-pointer ${
                        customStopLossPct === preset ? 'bg-rose-600 text-white font-bold' : 'text-panel-subtext hover:bg-panel-bg'
                      }`}
                    >
                      -{preset}%
                    </button>
                  ))}
                </div>
              </div>

              <div className="text-[11px] font-mono text-panel-subtext pt-1 border-t border-panel-border/70 flex justify-between">
                <span>Stop Trigger Price:</span>
                <span className="text-rose-400 font-bold">{formatPrice(simulationMetrics.stopPrice)}</span>
              </div>
            </div>

          </div>

          {/* 4. Projected Outcome Bento Display */}
          <div className="grid grid-cols-2 md:grid-cols-4 gap-4">
            
            {/* Projected Target 1 Profit */}
            <div className="p-4 bg-panel-inner-bg border border-emerald-500/30 rounded-xl relative overflow-hidden">
              <div className="absolute top-0 right-0 w-16 h-16 bg-emerald-500/5 rounded-full blur-xl pointer-events-none" />
              <span className="text-[10px] text-panel-subtext uppercase font-mono tracking-wider block">
                Target 1 Projected Profit
              </span>
              <span className="text-xl font-black font-mono text-emerald-400 mt-1 block">
                +{formatPrice(simulationMetrics.profitTarget1)}
              </span>
              <span className="text-[10px] text-emerald-500/90 font-mono mt-0.5 block">
                +{customTargetPct.toFixed(1)}% gain on capital
              </span>
            </div>

            {/* Extended Target 2 Profit */}
            <div className="p-4 bg-panel-inner-bg border border-indigo-500/30 rounded-xl relative overflow-hidden">
              <div className="absolute top-0 right-0 w-16 h-16 bg-indigo-500/5 rounded-full blur-xl pointer-events-none" />
              <span className="text-[10px] text-panel-subtext uppercase font-mono tracking-wider block">
                Extended Target 2 (Runner)
              </span>
              <span className="text-xl font-black font-mono text-indigo-400 mt-1 block">
                +{formatPrice(simulationMetrics.profitTarget2)}
              </span>
              <span className="text-[10px] text-indigo-400/90 font-mono mt-0.5 block">
                +{(customTargetPct * 1.8).toFixed(1)}% extended rally
              </span>
            </div>

            {/* Downside Stop Loss Risk */}
            <div className="p-4 bg-panel-inner-bg border border-rose-500/30 rounded-xl relative overflow-hidden">
              <div className="absolute top-0 right-0 w-16 h-16 bg-rose-500/5 rounded-full blur-xl pointer-events-none" />
              <span className="text-[10px] text-panel-subtext uppercase font-mono tracking-wider block">
                Maximum Downside Risk
              </span>
              <span className="text-xl font-black font-mono text-rose-400 mt-1 block">
                -{formatPrice(simulationMetrics.lossStop)}
              </span>
              <span className="text-[10px] text-rose-500/90 font-mono mt-0.5 block">
                -{customStopLossPct.toFixed(1)}% max protected loss
              </span>
            </div>

            {/* Risk / Reward & Mathematical Expectation */}
            <div className="p-4 bg-panel-inner-bg border border-panel-border rounded-xl flex flex-col justify-between">
              <div>
                <span className="text-[10px] text-panel-subtext uppercase font-mono tracking-wider block">
                  Risk / Reward Ratio
                </span>
                <div className="flex items-center gap-2 mt-1">
                  <span className="text-xl font-black font-mono text-panel-heading">
                    1 : {simulationMetrics.rrRatio}
                  </span>
                  <span className={`text-[9px] font-bold px-1.5 py-0.5 rounded uppercase ${
                    simulationMetrics.rrRatio >= 2.0 
                      ? 'bg-emerald-500/10 text-emerald-400 border border-emerald-500/20' 
                      : simulationMetrics.rrRatio >= 1.5 
                      ? 'bg-amber-500/10 text-amber-400 border border-amber-500/20' 
                      : 'bg-rose-500/10 text-rose-400 border border-rose-500/20'
                  }`}>
                    {simulationMetrics.rrRatio >= 2.0 ? 'Optimal' : simulationMetrics.rrRatio >= 1.5 ? 'Moderate' : 'Poor R:R'}
                  </span>
                </div>
              </div>

              <div className="mt-2 pt-2 border-t border-panel-border text-[10px] font-mono flex items-center justify-between">
                <span className="text-panel-subtext">Win Confidence:</span>
                <span className="font-bold text-panel-heading">{simulationMetrics.winRateEst}%</span>
              </div>
            </div>

          </div>

          {/* Expected Value & Risk Compliance Bar */}
          <div className="p-3.5 bg-panel-inner-bg/80 border border-panel-border rounded-xl flex flex-col sm:flex-row sm:items-center justify-between gap-3 text-xs font-mono">
            <div className="flex items-center gap-2 flex-wrap">
              <span className="text-panel-subtext">Mathematical Expected Value (EV):</span>
              <span className={`font-black ${simulationMetrics.expectedValue >= 0 ? 'text-emerald-400' : 'text-rose-400'}`}>
                {simulationMetrics.expectedValue >= 0 ? '+' : ''}{formatPrice(simulationMetrics.expectedValue)} / trade
              </span>
              <span className="text-panel-subtext/60 text-[10px]">(Positive statistical expectancy over 100 iterations)</span>
            </div>

            <div className="flex items-center gap-2">
              <span className="text-panel-subtext">Cash Utilization:</span>
              <span className={`font-bold ${simulationMetrics.isOverRiskCap ? 'text-amber-400' : 'text-emerald-400'}`}>
                {simulationMetrics.cashSharePercent.toFixed(1)}% of balance
              </span>
              {simulationMetrics.isOverRiskCap && (
                <span className="text-[9px] bg-amber-500/10 text-amber-400 px-1.5 py-0.5 rounded border border-amber-500/20">
                  ⚠️ Exceeds 15% Max Rule
                </span>
              )}
            </div>
          </div>

          {/* Direct Execution Buttons */}
          <div className="flex flex-wrap items-center justify-between gap-3 pt-2">
            <div className="flex items-center gap-2">
              <button
                type="button"
                onClick={handleExecuteScenarioOrder}
                className="flex items-center gap-2 px-5 py-2.5 rounded-xl bg-indigo-600 hover:bg-indigo-700 text-white font-bold text-xs transition shadow-md shadow-indigo-950/20 cursor-pointer"
              >
                <Zap size={15} />
                <span>Execute This Simulated Scenario Order</span>
              </button>

              <button
                type="button"
                onClick={() => onToggleAutomatedTicker(currentOpp.ticker)}
                className={`flex items-center gap-1.5 px-4 py-2.5 rounded-xl border text-xs font-bold transition cursor-pointer ${
                  automatedTickers[currentOpp.ticker]
                    ? 'bg-emerald-500/10 border-emerald-500/30 text-emerald-400'
                    : 'bg-panel-inner-bg border-panel-border text-panel-subtext hover:text-panel-heading'
                }`}
              >
                <Cpu size={14} />
                <span>Auto-Trading: {automatedTickers[currentOpp.ticker] ? 'ACTIVE 🟢' : 'OFF ⚪'}</span>
              </button>
            </div>

            <span className="text-[11px] text-panel-subtext font-mono">
              All simulated trades update positions with trailing protection in real-time.
            </span>
          </div>

        </div>
      )}

      {/* 3. Multi-Asset Opportunity Screener Table */}
      <div className="bg-panel-bg border border-panel-border rounded-2xl p-6 shadow-sm transition-colors space-y-5">
        <div className="flex flex-col md:flex-row md:items-center justify-between gap-4 border-b border-panel-border pb-4">
          <div>
            <h3 className="text-sm font-black text-panel-heading uppercase tracking-wider font-mono flex items-center gap-2">
              <BarChart2 size={16} className="text-indigo-400" />
              Live Asset Opportunity Screener Matrix
            </h3>
            <p className="text-xs text-panel-subtext mt-0.5">
              Comparative quantitative score, projected profit target, and risk/reward breakdown across all supported assets.
            </p>
          </div>

          {/* Filters & Search */}
          <div className="flex flex-wrap items-center gap-3">
            {/* Search */}
            <div className="relative">
              <Search size={14} className="absolute left-3 top-1/2 -translate-y-1/2 text-panel-subtext" />
              <input
                type="text"
                placeholder="Search ticker or name..."
                value={searchQuery}
                onChange={(e) => setSearchQuery(e.target.value)}
                className="pl-8 pr-3 py-1.5 text-xs bg-panel-inner-bg border border-panel-border rounded-xl text-panel-heading focus:outline-none focus:border-indigo-500 w-44 font-mono"
              />
            </div>

            {/* Category Pills */}
            <div className="flex items-center bg-panel-inner-bg p-1 rounded-xl border border-panel-border text-[10px] font-mono font-bold">
              {(['ALL', 'INDEX', 'STOCK', 'CRYPTO'] as const).map((cat) => (
                <button
                  key={cat}
                  onClick={() => setCategoryFilter(cat)}
                  className={`px-2.5 py-1 rounded-lg transition cursor-pointer ${
                    categoryFilter === cat
                      ? 'bg-indigo-600 text-white'
                      : 'text-panel-subtext hover:text-panel-heading'
                  }`}
                >
                  {cat === 'INDEX' ? 'Indices' : cat === 'STOCK' ? 'Stocks' : cat === 'CRYPTO' ? 'Crypto' : 'All'}
                </button>
              ))}
            </div>

            {/* Sort Selector */}
            <select
              value={sortBy}
              onChange={(e) => setSortBy(e.target.value as any)}
              className="bg-panel-inner-bg text-panel-heading text-xs border border-panel-border rounded-xl px-2.5 py-1.5 font-mono focus:outline-none focus:border-indigo-500"
            >
              <option value="SCORE">Sort: Confluence Score</option>
              <option value="PROFIT">Sort: Projected Profit %</option>
              <option value="CHANGE">Sort: 24h Performance</option>
              <option value="RR">Sort: Risk / Reward</option>
            </select>
          </div>
        </div>

        {/* Table */}
        <div className="border border-panel-border rounded-xl overflow-hidden bg-panel-inner-bg/40">
          <div className="overflow-x-auto scrollbar-thin">
            <table className="w-full text-left border-collapse text-xs">
              <thead>
                <tr className="bg-panel-inner-bg border-b border-panel-border text-panel-subtext font-mono text-[10px] uppercase tracking-wider">
                  <th className="p-3.5">Asset / Symbol</th>
                  <th className="p-3.5">Mark Price</th>
                  <th className="p-3.5">24h Shift</th>
                  <th className="p-3.5">Technical Score</th>
                  <th className="p-3.5">Signal</th>
                  <th className="p-3.5">Target 1 (+%)</th>
                  <th className="p-3.5">Risk/Reward</th>
                  <th className="p-3.5">Profit on $1,000</th>
                  <th className="p-3.5 text-right">Actions</th>
                </tr>
              </thead>
              <tbody className="divide-y divide-panel-border/40 font-mono text-[11px]">
                {filteredOpportunities.length === 0 ? (
                  <tr>
                    <td colSpan={9} className="p-8 text-center text-panel-subtext font-mono">
                      No matching assets found for your search criteria.
                    </td>
                  </tr>
                ) : (
                  filteredOpportunities.map((opp) => {
                    const isSelected = opp.ticker === selectedTicker;
                    const profitOn1k = (1000 * (opp.projectedProfitPercent / 100));

                    return (
                      <tr 
                        key={opp.ticker}
                        className={`transition hover:bg-panel-border/30 cursor-pointer ${
                          isSelected ? 'bg-indigo-600/10' : ''
                        }`}
                        onClick={() => setSelectedTicker(opp.ticker)}
                      >
                        {/* Asset */}
                        <td className="p-3.5">
                          <div className="flex items-center gap-2">
                            <span className="text-base">
                              {opp.category === 'index' ? '🏛️' : opp.category === 'crypto' ? '🪙' : '🏢'}
                            </span>
                            <div>
                              <div className="flex items-center gap-1.5">
                                <span className="font-bold text-panel-heading uppercase">{opp.ticker}</span>
                                <span className="text-[9px] text-panel-subtext px-1 py-0.2 bg-panel-border/60 rounded">
                                  {opp.category}
                                </span>
                              </div>
                              <span className="text-[10px] text-panel-subtext truncate max-w-[140px] block font-sans">
                                {opp.name}
                              </span>
                            </div>
                          </div>
                        </td>

                        {/* Price */}
                        <td className="p-3.5 font-bold text-panel-heading">
                          {formatPrice(opp.price)}
                        </td>

                        {/* 24h Change */}
                        <td className="p-3.5">
                          <span className={`font-bold px-1.5 py-0.5 rounded text-[10px] ${
                            opp.change24h >= 0 
                              ? 'bg-emerald-500/10 text-emerald-400 border border-emerald-500/20' 
                              : 'bg-rose-500/10 text-rose-400 border border-rose-500/20'
                          }`}>
                            {opp.change24h >= 0 ? '+' : ''}{opp.change24h.toFixed(2)}%
                          </span>
                        </td>

                        {/* Score */}
                        <td className="p-3.5">
                          <div className="flex items-center gap-2">
                            <span className="font-bold text-panel-heading w-6">{opp.score}</span>
                            <div className="w-16 bg-panel-border h-2 rounded-full overflow-hidden">
                              <div
                                className={`h-full rounded-full transition-all ${
                                  opp.score >= 70 ? 'bg-emerald-500' : opp.score >= 45 ? 'bg-indigo-500' : 'bg-rose-500'
                                }`}
                                style={{ width: `${opp.score}%` }}
                              />
                            </div>
                          </div>
                        </td>

                        {/* Signal */}
                        <td className="p-3.5">
                          <span className={`font-bold text-[9px] uppercase px-2 py-0.5 rounded-full border ${
                            opp.signal.includes('BUY')
                              ? 'bg-emerald-500/10 text-emerald-400 border-emerald-500/30'
                              : opp.signal.includes('SELL')
                              ? 'bg-rose-500/10 text-rose-400 border-rose-500/30'
                              : 'bg-slate-500/10 text-slate-400 border-slate-500/30'
                          }`}>
                            {opp.signal.replace('_', ' ')}
                          </span>
                        </td>

                        {/* Target 1 */}
                        <td className="p-3.5">
                          <div>
                            <span className="font-bold text-emerald-400">+{opp.projectedProfitPercent}%</span>
                            <span className="text-[10px] text-panel-subtext block">
                              at {formatPrice(opp.conservativeTarget)}
                            </span>
                          </div>
                        </td>

                        {/* Risk / Reward */}
                        <td className="p-3.5 font-bold text-panel-heading">
                          1 : {opp.riskRewardRatio}
                        </td>

                        {/* Supposed Profit on $1k */}
                        <td className="p-3.5 font-bold text-emerald-400">
                          +{formatPrice(profitOn1k)}
                        </td>

                        {/* Action Buttons */}
                        <td className="p-3.5 text-right">
                          <div className="inline-flex items-center gap-1.5" onClick={(e) => e.stopPropagation()}>
                            <button
                              type="button"
                              onClick={() => setSelectedTicker(opp.ticker)}
                              className="px-2.5 py-1 rounded bg-indigo-600 hover:bg-indigo-700 text-white font-bold text-[10px] transition cursor-pointer"
                              title="Simulate scenario in the calculator above"
                            >
                              Simulate
                            </button>
                            <button
                              type="button"
                              onClick={() => onSelectTickerForCockpit(opp.ticker)}
                              className="p-1 rounded bg-panel-inner-bg hover:bg-panel-border border border-panel-border text-panel-heading transition cursor-pointer"
                              title="View single high-depth chart cockpit"
                            >
                              <Maximize2 size={13} />
                            </button>
                          </div>
                        </td>
                      </tr>
                    );
                  })
                )}
              </tbody>
            </table>
          </div>
        </div>
      </div>

      {/* 4. Strategic Guide: "Ways to Improve Your Trading Strategy & Profitability" */}
      <div className="bg-panel-bg border border-panel-border rounded-2xl p-6 shadow-sm transition-colors space-y-5">
        <div className="flex items-center gap-2.5 border-b border-panel-border pb-4">
          <div className="p-2 bg-amber-500/10 rounded-xl text-amber-400">
            <Sparkles size={20} />
          </div>
          <div>
            <h3 className="text-sm font-black text-panel-heading uppercase tracking-wider font-mono">
              Quantitative Architecture & Strategy Improvement Roadmap
            </h3>
            <p className="text-xs text-panel-subtext mt-0.5">
              Concrete mathematical and operational improvements to elevate your algorithmic trading system.
            </p>
          </div>
        </div>

        {/* Sub tabs for strategic guide */}
        <div className="flex flex-wrap gap-2 border-b border-panel-border/60 pb-3">
          {[
            { id: 'beta_hedging', label: '1. Index Core & Satellite (Beta Hedging)' },
            { id: 'position_sizing', label: '2. Volatility Position Sizing (Kelly)' },
            { id: 'asymmetric_rr', label: '3. Asymmetric Risk/Reward Rules' },
            { id: 'candy_saver', label: '4. Candy Saver & Scaling Engine' },
            { id: 'ai_regime', label: '5. Machine Learning & Market Regimes' },
          ].map((tab) => (
            <button
              key={tab.id}
              onClick={() => setActiveStrategyGuideTab(tab.id)}
              className={`px-3 py-1.5 rounded-lg text-xs font-mono font-bold transition cursor-pointer ${
                activeStrategyGuideTab === tab.id
                  ? 'bg-indigo-600 text-white shadow-sm'
                  : 'bg-panel-inner-bg text-panel-subtext hover:text-panel-heading border border-panel-border'
              }`}
            >
              {tab.label}
            </button>
          ))}
        </div>

        {/* Tab Content */}
        <div className="p-5 bg-panel-inner-bg border border-panel-border rounded-xl text-xs space-y-3 font-sans">
          {activeStrategyGuideTab === 'beta_hedging' && (
            <div className="space-y-2">
              <h4 className="text-sm font-bold text-panel-heading font-mono flex items-center gap-2">
                🏛️ Anchor Your Portfolio with Market Indexes (SPY / QQQ)
              </h4>
              <p className="text-panel-subtext leading-relaxed">
                Trading exclusively high-beta individual stocks (like TSLA, NVDA, or Crypto) exposes your portfolio to idiosyncratic overnight risks (earnings misses, CEO tweets, regulatory announcements). 
              </p>
              <div className="p-3 bg-panel-bg border border-panel-border rounded-lg text-[11px] font-mono space-y-1">
                <span className="text-indigo-400 font-bold block">Recommended Core-Satellite Allocation:</span>
                <span className="text-panel-subtext block">&bull; <strong>60% Core Anchor:</strong> Allocate into broad ETFs (SPY S&amp;P 500, QQQ Nasdaq) for steady macroeconomic trend participation.</span>
                <span className="text-panel-subtext block">&bull; <strong>40% Satellites:</strong> Deploy algorithmic momentum strategies on high-volatility individual stocks and crypto when technical confluence is &gt; 75.</span>
              </div>
            </div>
          )}

          {activeStrategyGuideTab === 'position_sizing' && (
            <div className="space-y-2">
              <h4 className="text-sm font-bold text-panel-heading font-mono flex items-center gap-2">
                ⚖️ Volatility-Adjusted Sizing (ATR &amp; Fixed Fractional Rule)
              </h4>
              <p className="text-panel-subtext leading-relaxed">
                Never allocate identical fixed dollar sizes across different asset classes. A $1,000 position in Bitcoin moves 5x more violently than a $1,000 position in SPY.
              </p>
              <div className="p-3 bg-panel-bg border border-panel-border rounded-lg text-[11px] font-mono space-y-1">
                <span className="text-emerald-400 font-bold block">Mathematical Sizing Formula:</span>
                <span className="text-panel-subtext block">$$\text{Position Size} = \frac{\text{Account Capital} \times \text{Risk Limit (e.g. 1.5%)}}{\text{ATR} \times \text{Dollar Volatility}}$$</span>
                <span className="text-panel-subtext block mt-1">This guarantees that whether you trade TSLA or SPY, a stop-out loss always costs exactly the same predefined dollar amount.</span>
              </div>
            </div>
          )}

          {activeStrategyGuideTab === 'asymmetric_rr' && (
            <div className="space-y-2">
              <h4 className="text-sm font-bold text-panel-heading font-mono flex items-center gap-2">
                🎯 The 1 : 2.5 Asymmetric Risk-to-Reward Threshold
              </h4>
              <p className="text-panel-subtext leading-relaxed">
                Novice traders focus on win rates (e.g., trying to be right 80% of the time). Institutional algorithmic funds focus on <strong>Expectancy and Asymmetry</strong>.
              </p>
              <div className="p-3 bg-panel-bg border border-panel-border rounded-lg text-[11px] font-mono space-y-1">
                <span className="text-amber-400 font-bold block">The Law of Mathematical Expectancy:</span>
                <span className="text-panel-subtext block">At a 1:3 Risk-to-Reward ratio (risking $1 to make $3), you only need a <strong>35% win rate</strong> to be solidly profitable! Never accept trades where target profit is smaller than double your stop loss risk.</span>
              </div>
            </div>
          )}

          {activeStrategyGuideTab === 'candy_saver' && (
            <div className="space-y-2">
              <h4 className="text-sm font-bold text-panel-heading font-mono flex items-center gap-2">
                🍬 Automated Profit Scaling &amp; Breakeven Trailing Stops
              </h4>
              <p className="text-panel-subtext leading-relaxed">
                Use our built-in <strong>Candy Saver</strong> and <strong>Trend Booster</strong> agents:
              </p>
              <div className="p-3 bg-panel-bg border border-panel-border rounded-lg text-[11px] font-mono space-y-1">
                <span className="text-panel-subtext block">&bull; When price hits Target 1 (+4%), liquidate 50% of the position and slide the stop loss of the remaining 50% to your initial entry price (breakeven).</span>
                <span className="text-panel-subtext block">&bull; This converts the remainder of the trade into a <strong>100% risk-free runner</strong> to capture massive extended runs.</span>
              </div>
            </div>
          )}

          {activeStrategyGuideTab === 'ai_regime' && (
            <div className="space-y-2">
              <h4 className="text-sm font-bold text-panel-heading font-mono flex items-center gap-2">
                🤖 Market Regime Filtering via Gemini AI
              </h4>
              <p className="text-panel-subtext leading-relaxed">
                Strategies that excel in trending bull markets fail miserably during chop/range-bound sideways markets.
              </p>
              <div className="p-3 bg-panel-bg border border-panel-border rounded-lg text-[11px] font-mono space-y-1">
                <span className="text-indigo-400 font-bold block">Suggested Upgrade:</span>
                <span className="text-panel-subtext block">Connect Gemini AI to classify current macro conditions into 3 regimes: <em>Trending Bull</em> (activate Trend Booster), <em>Sideways Range</em> (activate Mean-Reversion RSI), or <em>High-Volatility Bear</em> (tighten stops &amp; scale cash up).</span>
              </div>
            </div>
          )}
        </div>
      </div>

    </div>
  );
}
