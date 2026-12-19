import express from 'express';
import http from 'http';
import { WebSocketServer, WebSocket as WSWebSocket } from 'ws';
import path from 'path';
import { createServer as createViteServer } from 'vite';
import dotenv from 'dotenv';

dotenv.config();

const app = express();
const server = http.createServer(app);
const PORT = 3000;

app.use(express.json());

// API routes first
app.get('/api/health', (req, res) => {
  res.json({
    status: 'ok',
    environment: process.env.NODE_ENV || 'development',
    alpacaConfigured: !!(process.env.ALPACA_API_KEY_ID && process.env.ALPACA_API_SECRET_KEY),
    polygonConfigured: !!process.env.POLYGON_API_KEY
  });
});

// Helper: Extract and validate Broker Credentials (supports both .env and client-provided headers)
function getBrokerCredentials(req: express.Request) {
  const headerKey = req.headers['x-broker-key'] as string | undefined;
  const headerSecret = req.headers['x-broker-secret'] as string | undefined;
  const headerLive = req.headers['x-broker-live'] === 'true';
  const headerBaseUrl = req.headers['x-broker-base-url'] as string | undefined;

  const envKey = process.env.ALPACA_API_KEY_ID;
  const envSecret = process.env.ALPACA_API_SECRET_KEY;
  const envLive = process.env.ALPACA_LIVE === 'true';

  const key = (headerKey && !headerKey.includes('your_')) ? headerKey : envKey;
  const secret = (headerSecret && !headerSecret.includes('your_')) ? headerSecret : envSecret;
  const isLive = headerKey ? headerLive : envLive;

  const isValid = !!(key && secret && !key.includes('your_') && !secret.includes('your_'));
  const baseUrl = headerBaseUrl || (isLive 
    ? 'https://api.alpaca.markets' 
    : (process.env.ALPACA_PAPER_BASE_URL || 'https://paper-api.alpaca.markets'));

  return { key, secret, isLive, isValid, baseUrl };
}

// ============================================================================
// Real Broker Integration Endpoints (Alpaca / Live Exchange Routes)
// ============================================================================

// 1. GET /api/broker/account - Fetch live account equity, buying power, and cash
app.get('/api/broker/account', async (req, res) => {
  const { key, secret, isLive, isValid, baseUrl } = getBrokerCredentials(req);

  if (!isValid) {
    return res.json({
      connected: false,
      isLive,
      message: 'No active broker credentials configured. Running in sandbox mode.'
    });
  }

  try {
    console.log(`[BrokerProxy] Verifying account credentials with ${baseUrl}...`);
    const response = await fetch(`${baseUrl}/v2/account`, {
      headers: {
        'APCA-API-KEY-ID': key!,
        'APCA-API-SECRET-KEY': secret!,
      }
    });

    if (response.ok) {
      const data = await response.json();
      console.log(`[BrokerProxy] Successfully connected to Alpaca account: ${data.account_number}`);
      return res.json({
        connected: true,
        isLive,
        provider: 'alpaca',
        account: {
          id: data.id,
          accountNumber: data.account_number,
          status: data.status,
          currency: data.currency,
          cash: Number(data.cash),
          portfolioValue: Number(data.portfolio_value),
          buyingPower: Number(data.buying_power),
          equity: Number(data.equity),
          multiplier: data.multiplier,
          patternDayTrader: data.pattern_day_trader,
          tradingBlocked: data.trading_blocked,
          transfersBlocked: data.transfers_blocked,
          accountBlocked: data.account_blocked,
          createdAt: data.created_at
        }
      });
    } else {
      const errorText = await response.text();
      console.warn(`[BrokerProxy] Alpaca credentials rejected (${response.status}): ${errorText}`);
      return res.status(response.status).json({
        connected: false,
        error: `Alpaca rejected credentials: ${errorText || response.statusText}`
      });
    }
  } catch (error: any) {
    console.error(`[BrokerProxy] Error connecting to broker: ${error.message}`);
    return res.status(500).json({
      connected: false,
      error: `Broker connection error: ${error.message}`
    });
  }
});

// 2. GET /api/broker/positions - Fetch real open positions from broker
app.get('/api/broker/positions', async (req, res) => {
  const { key, secret, isValid, baseUrl } = getBrokerCredentials(req);
  if (!isValid) {
    return res.json({ connected: false, positions: [] });
  }

  try {
    const response = await fetch(`${baseUrl}/v2/positions`, {
      headers: {
        'APCA-API-KEY-ID': key!,
        'APCA-API-SECRET-KEY': secret!,
      }
    });

    if (response.ok) {
      const data = await response.json();
      const mappedPositions = data.map((p: any) => ({
        ticker: p.symbol,
        quantity: Number(p.qty),
        averagePrice: Number(p.avg_entry_price),
        currentPrice: Number(p.current_price),
        unrealizedPnL: Number(p.unrealized_pl),
        marketValue: Number(p.market_value),
        changeToday: Number(p.change_today),
        is_live: true
      }));
      return res.json({ connected: true, positions: mappedPositions });
    } else {
      return res.json({ connected: false, positions: [] });
    }
  } catch (error: any) {
    return res.json({ connected: false, error: error.message, positions: [] });
  }
});

// 3. POST /api/broker/order - Submit real Market or Limit order to broker
app.post('/api/broker/order', async (req, res) => {
  const { key, secret, isValid, baseUrl, isLive } = getBrokerCredentials(req);
  const { ticker, side, qty, type = 'market', limitPrice } = req.body;

  if (!isValid) {
    return res.status(400).json({
      success: false,
      error: 'No active broker credentials configured. Configure your Alpaca API Key in settings.'
    });
  }

  if (!ticker || !side || !qty) {
    return res.status(400).json({
      success: false,
      error: 'Missing required order parameters: ticker, side, qty'
    });
  }

  const symbol = String(ticker).toUpperCase();
  const isCrypto = symbol.includes('BTC') || symbol.includes('ETH') || (symbol.includes('USD') && !['AAPL', 'MSFT', 'TSLA', 'NVDA', 'AMZN'].includes(symbol));
  let alpacaSymbol = symbol;
  if (symbol === 'BTC_USD') alpacaSymbol = 'BTC/USD';
  if (symbol === 'ETH_USD') alpacaSymbol = 'ETH/USD';

  const orderPayload: any = {
    symbol: alpacaSymbol,
    qty: String(qty),
    side: String(side).toLowerCase(),
    type: String(type).toLowerCase(),
    time_in_force: isCrypto ? 'gtc' : 'day'
  };

  if (type.toLowerCase() === 'limit' && limitPrice) {
    orderPayload.limit_price = String(limitPrice);
  }

  console.log(`[BrokerProxy] Routing real ${orderPayload.side} order for ${orderPayload.qty} ${alpacaSymbol} to ${baseUrl}...`);

  try {
    const startTime = Date.now();
    const response = await fetch(`${baseUrl}/v2/orders`, {
      method: 'POST',
      headers: {
        'APCA-API-KEY-ID': key!,
        'APCA-API-SECRET-KEY': secret!,
        'Content-Type': 'application/json'
      },
      body: JSON.stringify(orderPayload)
    });

    const latencyMs = Date.now() - startTime;

    if (response.ok) {
      const data = await response.json();
      console.log(`[BrokerProxy] Order accepted by Alpaca: ${data.id}`);
      return res.json({
        success: true,
        isLive,
        latencyMs,
        order: {
          id: data.id,
          ticker: symbol,
          side: data.side.toUpperCase(),
          type: data.type.toUpperCase(),
          quantity: Number(data.qty),
          filledQty: Number(data.filled_qty || 0),
          price: Number(data.filled_avg_price || req.body.price || 0),
          status: data.status.toUpperCase(),
          createdAt: data.created_at,
          submittedAt: data.submitted_at,
          raw: data
        }
      });
    } else {
      const errorText = await response.text();
      console.warn(`[BrokerProxy] Order failed with status ${response.status}: ${errorText}`);
      return res.status(response.status).json({
        success: false,
        error: errorText || response.statusText,
        status: response.status
      });
    }
  } catch (error: any) {
    console.error(`[BrokerProxy] Connection error sending order: ${error.message}`);
    return res.status(500).json({
      success: false,
      error: error.message
    });
  }
});

// 4. DELETE /api/broker/positions/:symbol - Liquidate position on live exchange
app.delete('/api/broker/positions/:symbol', async (req, res) => {
  const { key, secret, isValid, baseUrl } = getBrokerCredentials(req);
  if (!isValid) {
    return res.status(400).json({ success: false, error: 'No active broker credentials' });
  }

  let symbol = req.params.symbol.toUpperCase();
  if (symbol === 'BTC_USD') symbol = 'BTC/USD';
  if (symbol === 'ETH_USD') symbol = 'ETH/USD';

  try {
    const response = await fetch(`${baseUrl}/v2/positions/${encodeURIComponent(symbol)}`, {
      method: 'DELETE',
      headers: {
        'APCA-API-KEY-ID': key!,
        'APCA-API-SECRET-KEY': secret!,
      }
    });

    if (response.ok) {
      const data = await response.json();
      return res.json({ success: true, result: data });
    } else {
      const err = await response.text();
      return res.status(response.status).json({ success: false, error: err });
    }
  } catch (error: any) {
    return res.status(500).json({ success: false, error: error.message });
  }
});

// 5. GET /api/broker/orders - Fetch real historical/open orders from broker
app.get('/api/broker/orders', async (req, res) => {
  const { key, secret, isValid, baseUrl } = getBrokerCredentials(req);
  if (!isValid) {
    return res.json({ connected: false, orders: [] });
  }

  try {
    const response = await fetch(`${baseUrl}/v2/orders?status=all&limit=50`, {
      headers: {
        'APCA-API-KEY-ID': key!,
        'APCA-API-SECRET-KEY': secret!,
      }
    });

    if (response.ok) {
      const data = await response.json();
      return res.json({ connected: true, orders: data });
    } else {
      return res.json({ connected: false, orders: [] });
    }
  } catch (error: any) {
    return res.json({ connected: false, error: error.message, orders: [] });
  }
});

// ============================================================================
// TradingView Webhook Alert Bridge & Execution Engine
// ============================================================================

interface TradingViewWebhookEvent {
  id: string;
  timestamp: string;
  ticker: string;
  action: string;
  qty: number;
  price?: number;
  type: string;
  strategy?: string;
  comment?: string;
  status: 'EXECUTED_BROKER' | 'PAPER_RECORDED' | 'REJECTED' | 'ERROR';
  brokerOrderId?: string;
  latencyMs?: number;
  error?: string;
  rawPayload: any;
}

const tradingViewEvents: TradingViewWebhookEvent[] = [];

// POST /api/webhook/tradingview - Webhook receiver for TradingView Pine Script alerts
app.post('/api/webhook/tradingview', async (req, res) => {
  const startTime = Date.now();
  const payload = req.body || {};

  console.log(`[TradingViewWebhook] Received alert:`, JSON.stringify(payload));

  // 1. Passphrase verification (if configured in env or localStorage)
  const envPass = process.env.TRADINGVIEW_WEBHOOK_PASSPHRASE;
  const providedPass = payload.passphrase || req.headers['x-webhook-passphrase'];

  if (envPass && envPass !== 'your_tradingview_passphrase' && providedPass !== envPass) {
    console.warn(`[TradingViewWebhook] Unauthorized: invalid passphrase`);
    return res.status(401).json({
      success: false,
      error: 'Unauthorized: invalid or missing passphrase'
    });
  }

  // 2. Extract and sanitize order parameters
  const rawTicker = payload.ticker || payload.symbol || payload.asset || 'AAPL';
  let ticker = String(rawTicker).toUpperCase().trim();
  // Strip exchange prefix if present (e.g. NASDAQ:AAPL -> AAPL, COINBASE:BTCUSD -> BTC_USD)
  if (ticker.includes(':')) {
    ticker = ticker.split(':')[1];
  }
  if (ticker === 'BTCUSD' || ticker === 'BTC/USD') ticker = 'BTC_USD';
  if (ticker === 'ETHUSD' || ticker === 'ETH/USD') ticker = 'ETH_USD';

  const rawAction = payload.action || payload.side || 'BUY';
  const action = String(rawAction).toUpperCase().trim();
  const qty = Number(payload.qty || payload.quantity || 1);
  const orderType = String(payload.type || 'MARKET').toUpperCase();
  const limitPrice = payload.price ? Number(payload.price) : undefined;
  const strategyName = payload.strategy || 'TradingView Alert';
  const comment = payload.comment || 'Executed via TradingView Webhook Bridge';

  const eventId = `tv-${Date.now()}-${Math.floor(Math.random() * 1000)}`;

  // 3. Broker Execution via Alpaca if credentials configured
  const { key, secret, isLive, isValid, baseUrl } = getBrokerCredentials(req);

  if (isValid) {
    try {
      let alpacaSymbol = ticker;
      const isCrypto = ticker.includes('BTC') || ticker.includes('ETH') || ticker.includes('USD');
      if (ticker === 'BTC_USD') alpacaSymbol = 'BTC/USD';
      if (ticker === 'ETH_USD') alpacaSymbol = 'ETH/USD';

      const alpacaPayload: any = {
        symbol: alpacaSymbol,
        qty: String(qty),
        side: action.toLowerCase(),
        type: orderType.toLowerCase(),
        time_in_force: isCrypto ? 'gtc' : 'day'
      };

      if (orderType === 'LIMIT' && limitPrice) {
        alpacaPayload.limit_price = String(limitPrice);
      }

      console.log(`[TradingViewWebhook] Forwarding ${action} order for ${qty} ${alpacaSymbol} to ${baseUrl}...`);

      const alpacaRes = await fetch(`${baseUrl}/v2/orders`, {
        method: 'POST',
        headers: {
          'APCA-API-KEY-ID': key!,
          'APCA-API-SECRET-KEY': secret!,
          'Content-Type': 'application/json'
        },
        body: JSON.stringify(alpacaPayload)
      });

      const latencyMs = Date.now() - startTime;

      if (alpacaRes.ok) {
        const orderData = await alpacaRes.json();
        console.log(`[TradingViewWebhook] Alpaca filled order: ${orderData.id}`);

        const eventRecord: TradingViewWebhookEvent = {
          id: eventId,
          timestamp: new Date().toISOString(),
          ticker,
          action,
          qty,
          price: limitPrice,
          type: orderType,
          strategy: strategyName,
          comment,
          status: 'EXECUTED_BROKER',
          brokerOrderId: orderData.id,
          latencyMs,
          rawPayload: payload
        };

        tradingViewEvents.unshift(eventRecord);
        if (tradingViewEvents.length > 50) tradingViewEvents.pop();

        return res.json({
          success: true,
          status: 'EXECUTED_BROKER',
          isLive,
          latencyMs,
          brokerOrderId: orderData.id,
          order: orderData,
          event: eventRecord
        });
      } else {
        const errText = await alpacaRes.text();
        console.warn(`[TradingViewWebhook] Broker rejected order (${alpacaRes.status}): ${errText}`);

        const eventRecord: TradingViewWebhookEvent = {
          id: eventId,
          timestamp: new Date().toISOString(),
          ticker,
          action,
          qty,
          price: limitPrice,
          type: orderType,
          strategy: strategyName,
          comment,
          status: 'REJECTED',
          latencyMs,
          error: errText,
          rawPayload: payload
        };
        tradingViewEvents.unshift(eventRecord);
        if (tradingViewEvents.length > 50) tradingViewEvents.pop();

        return res.status(alpacaRes.status).json({
          success: false,
          error: `Broker rejected: ${errText}`,
          event: eventRecord
        });
      }
    } catch (err: any) {
      console.error(`[TradingViewWebhook] Order routing error: ${err.message}`);
      return res.status(500).json({
        success: false,
        error: `Order routing error: ${err.message}`
      });
    }
  }

  // Fallback: Sandbox / Paper Record Mode (when Alpaca keys are not active)
  const latencyMs = Date.now() - startTime;
  const eventRecord: TradingViewWebhookEvent = {
    id: eventId,
    timestamp: new Date().toISOString(),
    ticker,
    action,
    qty,
    price: limitPrice || 100,
    type: orderType,
    strategy: strategyName,
    comment,
    status: 'PAPER_RECORDED',
    latencyMs,
    rawPayload: payload
  };

  tradingViewEvents.unshift(eventRecord);
  if (tradingViewEvents.length > 50) tradingViewEvents.pop();

  console.log(`[TradingViewWebhook] Recorded simulated ${action} order for ${qty} ${ticker} (Sandbox mode)`);

  return res.json({
    success: true,
    status: 'PAPER_RECORDED',
    message: 'TradingView alert received & recorded in sandbox paper ledger',
    latencyMs,
    event: eventRecord
  });
});

// GET /api/webhook/tradingview/events - Retrieve recent webhook executions
app.get('/api/webhook/tradingview/events', (req, res) => {
  res.json({
    success: true,
    count: tradingViewEvents.length,
    events: tradingViewEvents
  });
});

// POST /api/webhook/tradingview/clear - Clear webhook logs
app.post('/api/webhook/tradingview/clear', (req, res) => {
  tradingViewEvents.length = 0;
  res.json({ success: true, message: 'TradingView webhook events cleared' });
});

// GET Historical Market Data from Alpaca/Polygon or fallback simulated walks
// GET Historical Market Data from Alpaca/Polygon or fallback simulated walks
app.get('/api/market/history', async (req, res) => {
  const { ticker = 'AAPL', timeframe = '5m', limit = '150' } = req.query;
  const symbol = String(ticker).toUpperCase();
  const requestedLimit = Math.min(parseInt(String(limit), 10) || 150, 500);

  const alpacaKeyId = process.env.ALPACA_API_KEY_ID;
  const alpacaSecret = process.env.ALPACA_API_SECRET_KEY;

  const isAlpacaActive = alpacaKeyId && alpacaSecret && 
                        !alpacaKeyId.includes('your_') && 
                        !alpacaSecret.includes('your_');

  if (isAlpacaActive) {
    try {
      console.log(`[MarketProxy] Fetching real history for ${symbol} via Alpaca API...`);
      let alpacaTf = '5Min';
      if (timeframe === '1m') alpacaTf = '1Min';
      if (timeframe === '5m') alpacaTf = '5Min';
      if (timeframe === '15m') alpacaTf = '15Min';
      if (timeframe === '1h') alpacaTf = '1Hour';
      if (timeframe === '1d') alpacaTf = '1Day';

      const isCrypto = symbol.includes('BTC') || symbol.includes('ETH') || (symbol.includes('USD') && !['AAPL', 'MSFT', 'TSLA', 'NVDA', 'AMZN'].includes(symbol));
      let alpacaSymbol = symbol;
      if (symbol === 'BTC_USD') {
        alpacaSymbol = 'BTC/USD';
      } else if (symbol === 'ETH_USD') {
        alpacaSymbol = 'ETH/USD';
      }

      const url = isCrypto
        ? `https://data.alpaca.markets/v1beta3/crypto/us/bars?symbols=${encodeURIComponent(alpacaSymbol)}&timeframe=${alpacaTf}&limit=${requestedLimit}`
        : `https://data.alpaca.markets/v2/stocks/bars?symbols=${symbol}&timeframe=${alpacaTf}&limit=${requestedLimit}&adjustment=all&feed=iex`;

      const response = await fetch(url, {
        headers: {
          'APCA-API-KEY-ID': alpacaKeyId!,
          'APCA-API-SECRET-KEY': alpacaSecret!
        }
      });

      if (response.ok) {
        const data = await response.json();
        const rawBars = data.bars?.[alpacaSymbol] || data.bars?.[symbol] || [];

        if (rawBars && rawBars.length > 0) {
          const mappedBars = rawBars.map((b: any) => ({
            time: new Date(b.t).toISOString(),
            open: Number(b.o),
            high: Number(b.h),
            low: Number(b.l),
            close: Number(b.c),
            volume: Number(b.v)
          }));

          return res.json({ provider: 'alpaca', symbol, bars: mappedBars });
        } else {
          console.warn(`[MarketProxy] Alpaca returned 0 bars for ${symbol}. Falling back to simulation engine.`);
        }
      } else {
        const errorText = await response.text();
        console.warn(`[MarketProxy] Alpaca API status ${response.status}: ${errorText || response.statusText}. Falling back to simulation engine.`);
      }
    } catch (error: any) {
      console.warn(`[MarketProxy] Connection error to Alpaca for ${symbol}: ${error.message}. Falling back to simulation engine.`);
    }
  }

  // Fallback: Generate realistic high-precision market bars
  console.log(`[MarketProxy] Serving synthetic bars for ${symbol}...`);
  const fallbackBars = generateRealisticHistory(symbol, requestedLimit);
  return res.json({ provider: 'simulated_fallback', symbol, bars: fallbackBars });
});

// Helper: Generate realistic stock historical prices
function generateRealisticHistory(symbol: string, length: number) {
  // Setup baseline stock prices
  const basePrices: Record<string, number> = {
    SPY: 512.40,
    QQQ: 442.80,
    DIA: 395.10,
    AAPL: 180.50,
    MSFT: 420.20,
    TSLA: 175.80,
    NVDA: 950.40,
    BTC: 67000.00,
    BTC_USD: 67000.00,
    ETH: 3500.00,
    ETH_USD: 3500.00,
    AMZN: 185.10,
    META: 470.60,
    NFLX: 610.30,
    GOOGL: 172.40
  };

  const startPrice = basePrices[symbol] || 100.00;
  const bars: any[] = [];
  let currentClose = startPrice;
  const now = new Date();
  
  // Backdate bars
  for (let i = length - 1; i >= 0; i--) {
    const time = new Date(now.getTime() - i * 5 * 60 * 1000).toISOString();
    
    // Random walk with slight upward drift
    const changePercent = (Math.random() - 0.48) * 0.008; // -0.38% to +0.42%
    const open = currentClose * (1 + (Math.random() - 0.5) * 0.001);
    const close = open * (1 + changePercent);
    const high = Math.max(open, close) * (1 + Math.random() * 0.003);
    const low = Math.min(open, close) * (1 - Math.random() * 0.003);
    const volume = Math.floor(Math.random() * 50000) + 10000;

    bars.push({ time, open, high, low, close, volume });
    currentClose = close;
  }

  return bars;
}

// ============================================================================
// Websocket Server Setup (Live Market stream bridge)
// ============================================================================
const wss = new WebSocketServer({ noServer: true });

// Setup upgrade handler for WS
server.on('upgrade', (request, socket, head) => {
  const url = request.url || '';
  if (url.includes('/api/market/stream')) {
    wss.handleUpgrade(request, socket, head, (ws) => {
      wss.emit('connection', ws, request);
    });
  }
});

wss.on('connection', (ws: any, request) => {
  console.log('[WSProxy] Frontend connected to Live Stream bridge');
  let activeTicker = 'AAPL';
  let liveTimer: NodeJS.Timeout | null = null;
  let alpacaWS: any = null;

  const alpacaKeyId = process.env.ALPACA_API_KEY_ID;
  const alpacaSecret = process.env.ALPACA_API_SECRET_KEY;
  const isAlpacaActive = alpacaKeyId && alpacaSecret && 
                        !alpacaKeyId.includes('your_') && 
                        !alpacaSecret.includes('your_');

  // Helper to cleanup resources on socket close
  const cleanup = () => {
    if (liveTimer) {
      clearInterval(liveTimer);
      liveTimer = null;
    }
    if (alpacaWS) {
      try {
        alpacaWS.close();
      } catch (err) {}
      alpacaWS = null;
    }
  };

  ws.on('close', () => {
    console.log('[WSProxy] Frontend disconnected');
    cleanup();
  });

  ws.on('error', (err: any) => {
    console.error('[WSProxy] Socket error:', err.message);
    cleanup();
  });

  // Handle messages from client (e.g. subscribe to ticker)
  ws.on('message', (message: string) => {
    try {
      const data = JSON.parse(message);
      if (data.action === 'subscribe') {
        activeTicker = (data.ticker || 'AAPL').toUpperCase();
        console.log(`[WSProxy] Subscribing to: ${activeTicker}`);
        
        // Reset connection on subscription shift
        cleanup();

        if (isAlpacaActive) {
          setupAlpacaStream(activeTicker);
        } else {
          setupSimulationStream(activeTicker);
        }
      }
    } catch (err: any) {
      console.error('[WSProxy] Message parsing error:', err.message);
    }
  });

  // Flow A: Setup real-time Alpaca WebSocket stream
  const setupAlpacaStream = (symbol: string) => {
    console.log(`[WSProxy] Connecting to Alpaca real-time feed for ${symbol}...`);
    try {
      const isCrypto = symbol.includes('BTC') || symbol.includes('ETH') || (symbol.includes('USD') && !['AAPL', 'MSFT', 'TSLA', 'NVDA', 'AMZN'].includes(symbol));
      let alpacaSymbol = symbol;
      if (symbol === 'BTC_USD') {
        alpacaSymbol = 'BTC/USD';
      } else if (symbol === 'ETH_USD') {
        alpacaSymbol = 'ETH/USD';
      }

      const streamUrl = isCrypto 
        ? 'wss://stream.data.alpaca.markets/v1beta3/crypto/us' 
        : 'wss://stream.data.alpaca.markets/v2/iex';

      alpacaWS = new WSWebSocket(streamUrl);

      alpacaWS.on('open', () => {
        console.log('[WSProxy] Alpaca WS connected. Authenticating...');
      });

      alpacaWS.on('message', (dataStr: string) => {
        try {
          const msgs = JSON.parse(dataStr);
          for (const msg of msgs) {
            // 1. Handle initial connection verification
            if (msg.msg === 'connected') {
              alpacaWS.send(JSON.stringify({
                action: 'auth',
                key: alpacaKeyId,
                secret: alpacaSecret
              }));
            }
            // 2. Handle successful authorization -> Subscribe to minute bars & trades
            else if (msg.msg === 'authenticated') {
              console.log('[WSProxy] Alpaca WS authorized. Subscribing to bars...');
              alpacaWS.send(JSON.stringify({
                action: 'subscribe',
                bars: [alpacaSymbol],
                trades: [alpacaSymbol]
              }));
            }
            // 3. Handle stream payloads
            else if (msg.T === 'b' || msg.T === 't') {
              // Pipe real-time packet to the browser client
              if (ws.readyState === WSWebSocket.OPEN) {
                ws.send(JSON.stringify({
                  type: 'live',
                  ticker: symbol,
                  price: Number(msg.c || msg.p), // c for bar close, p for trade price
                  volume: Number(msg.v || msg.s), // v for bar volume, s for trade size
                  timestamp: msg.t,
                  data: msg
                }));
              }
            }
          }
        } catch (err: any) {
          console.error('[WSProxy] Alpaca stream processing error:', err.message);
        }
      });

      alpacaWS.on('error', (err: any) => {
        console.error('[WSProxy] Alpaca WS error:', err.message);
        setupSimulationStream(symbol); // Fallback to simulated on WS disconnect
      });

      alpacaWS.on('close', () => {
        console.log('[WSProxy] Alpaca WS connection closed');
      });
    } catch (error: any) {
      console.error('[WSProxy] Could not open Alpaca WS:', error.message);
      setupSimulationStream(symbol);
    }
  };

  // Flow B: High-Fidelity Simulation Stream (fallback)
  const setupSimulationStream = (symbol: string) => {
    const basePrices: Record<string, number> = {
      SPY: 512.40, QQQ: 442.80, DIA: 395.10,
      AAPL: 180.50, MSFT: 420.20, TSLA: 175.80, NVDA: 950.40,
      BTC: 67000.00, BTC_USD: 67000.00, ETH: 3500.00, ETH_USD: 3500.00,
      AMZN: 185.10, META: 470.60, NFLX: 610.30, GOOGL: 172.40
    };

    let lastPrice = basePrices[symbol] || 100.00;

    // Send mock ticks every 1 second
    liveTimer = setInterval(() => {
      const change = (Math.random() - 0.495) * 0.001; // subtle walk with slight drift
      lastPrice = lastPrice * (1 + change);
      const volume = Math.floor(Math.random() * 200) + 10;
      
      if (ws.readyState === WSWebSocket.OPEN) {
        ws.send(JSON.stringify({
          type: 'live',
          ticker: symbol,
          price: Number(lastPrice.toFixed(2)),
          volume,
          timestamp: new Date().toISOString()
        }));
      }
    }, 1000);
  };
});

// ============================================================================
// Express Production Asset Bundling & Fallbacks
// ============================================================================
if (process.env.NODE_ENV !== 'production') {
  createViteServer({
    server: { middlewareMode: true },
    appType: 'spa'
  }).then((vite) => {
    app.use(vite.middlewares);
    
    server.listen(PORT, '0.0.0.0', () => {
      console.log(`[DevServer] Full-Stack Running on http://localhost:${PORT}`);
    });
  });
} else {
  const distPath = path.join(process.cwd(), 'dist');
  app.use(express.static(distPath));
  
  app.get('*', (req, res) => {
    res.sendFile(path.join(distPath, 'index.html'));
  });

  server.listen(PORT, '0.0.0.0', () => {
    console.log(`[ProdServer] Full-Stack Running on port ${PORT}`);
  });
}
