package com.algo

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Window
import androidx.compose.ui.window.application
import androidx.compose.ui.window.rememberWindowState
import kotlinx.coroutines.launch

private val BgDark = Color(0xFF0A0A0A)
private val CardDark = Color(0xFF111111)
private val BorderDark = Color(0xFF262626)
private val AccentBlue = Color(0xFF3B82F6)
private val BullGreen = Color(0xFF10B981)
private val BearRed = Color(0xFFEF4444)

@Composable
fun AlgoTerminalApp() {
    val client = remember { EngineClient("http://127.0.0.1:8080") }
    val scope = rememberCoroutineScope()

    var accounts by remember { mutableStateOf<List<BrokerAccountDto>>(emptyList()) }
    var activeId by remember { mutableStateOf("") }
    var summary by remember { mutableStateOf<AccountSummaryDto?>(null) }
    var positions by remember { mutableStateOf<List<PositionDto>>(emptyList()) }
    var orders by remember { mutableStateOf<List<OrderResponseDto>>(emptyList()) }
    var wallets by remember { mutableStateOf<List<SubWalletDto>>(emptyList()) }
    var satelliteCapPct by remember { mutableStateOf(10.0) }
    var killSwitch by remember { mutableStateOf(false) }
    var auditRecords by remember { mutableStateOf<List<AuditRecordDto>>(emptyList()) }
    var topCharts by remember { mutableStateOf<List<ScannerResultDto>>(emptyList()) }
    var benchmarkRegimes by remember { mutableStateOf<Map<String, String>>(emptyMap()) }
    var selectedAssetFilter by remember { mutableStateOf("ALL") }
    var customWatchSymbol by remember { mutableStateOf("") }
    var lastScanUtc by remember { mutableStateOf("") }
    var statusMessage by remember { mutableStateOf("Connecting to C++20 AlgoEngine...") }
    var showAddDialog by remember { mutableStateOf(false) }

    // Order Ticket State
    var ticker by remember { mutableStateOf("AAPL") }
    var quantity by remember { mutableStateOf("1") }
    var orderType by remember { mutableStateOf("MARKET") }
    var selectedWalletId by remember { mutableStateOf("SCALP_INTRADAY") }
    var refPrice by remember { mutableStateOf("") }
    var limitPrice by remember { mutableStateOf("") }
    var stopLoss by remember { mutableStateOf("") }
    var takeProfit by remember { mutableStateOf("") }

    fun refreshAll() {
        scope.launch {
            try {
                val accList = client.listAccounts()
                accounts = accList.accounts
                activeId = accList.activeId

                val riskResp = client.getRiskWallets()
                wallets = riskResp.wallets
                satelliteCapPct = riskResp.satelliteCapPct
                killSwitch = riskResp.killSwitch
                auditRecords = client.getTelemetryAudit()
                val scanResp = client.getTopCharts()
                topCharts = scanResp.results
                benchmarkRegimes = scanResp.regimes
                lastScanUtc = scanResp.lastScanUtc

                if (activeId.isNotEmpty()) {
                    summary = client.getBrokerSummary()
                    positions = client.getPositions()
                    orders = client.getOrders()
                    statusMessage = if (summary?.connected == true) {
                        "Connected to ${summary?.provider} (${summary?.accountNumber})"
                    } else {
                        summary?.error ?: "Account not connected"
                    }
                } else {
                    summary = null
                    positions = emptyList()
                    orders = emptyList()
                    statusMessage = "No broker accounts configured. Click + Add Account."
                }
            } catch (e: Exception) {
                statusMessage = "C++ Engine unreachable: ${e.message}"
            }
        }
    }

    LaunchedEffect(Unit) { refreshAll() }

    MaterialTheme(colorScheme = darkColorScheme(background = BgDark, surface = CardDark)) {
        Surface(modifier = Modifier.fillMaxSize(), color = BgDark) {
            Row(modifier = Modifier.fillMaxSize().padding(16.dp), horizontalArrangement = Arrangement.spacedBy(16.dp)) {

                // Left Column: Broker Accounts & Risk-Gated Order Ticket
                Column(
                    modifier = Modifier.width(360.dp).fillMaxHeight(),
                    verticalArrangement = Arrangement.spacedBy(12.dp)
                ) {
                    // Accounts Card
                    Column(
                        modifier = Modifier.fillMaxWidth().background(CardDark, RoundedCornerShape(12.dp)).padding(14.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Text("Broker Vault Accounts", color = Color.White, fontWeight = FontWeight.Bold, fontSize = 15.sp)
                            Row {
                                IconButton(onClick = { refreshAll() }, modifier = Modifier.size(28.dp)) {
                                    Icon(Icons.Default.Refresh, contentDescription = "Refresh", tint = Color.LightGray)
                                }
                                IconButton(onClick = { showAddDialog = true }, modifier = Modifier.size(28.dp)) {
                                    Icon(Icons.Default.Add, contentDescription = "Add Account", tint = AccentBlue)
                                }
                            }
                        }

                        if (accounts.isEmpty()) {
                            Text("No accounts yet. Add Alpaca or MetaTrader 4/5.", color = Color.Gray, fontSize = 12.sp)
                        } else {
                            accounts.forEach { acc ->
                                val isActive = acc.id == activeId
                                Row(
                                    modifier = Modifier
                                        .fillMaxWidth()
                                        .background(if (isActive) AccentBlue.copy(alpha = 0.2f) else BgDark, RoundedCornerShape(8.dp))
                                        .border(1.dp, if (isActive) AccentBlue else Color.Transparent, RoundedCornerShape(8.dp))
                                        .clickable {
                                            scope.launch {
                                                client.setActiveAccount(acc.id)
                                                refreshAll()
                                            }
                                        }
                                        .padding(10.dp),
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    Column {
                                        Text(acc.label, color = Color.White, fontWeight = FontWeight.SemiBold, fontSize = 13.sp)
                                        Text(
                                            "${acc.provider} • ${acc.apiKeyMasked}",
                                            color = if (acc.isLive) BearRed else BullGreen,
                                            fontSize = 11.sp
                                        )
                                    }
                                    IconButton(
                                        onClick = {
                                            scope.launch {
                                                client.deleteAccount(acc.id)
                                                refreshAll()
                                            }
                                        },
                                        modifier = Modifier.size(24.dp)
                                    ) {
                                        Icon(Icons.Default.Delete, contentDescription = "Remove", tint = Color.Gray)
                                    }
                                }
                            }
                        }
                    }

                    // Order Ticket Card
                    Column(
                        modifier = Modifier.fillMaxWidth().background(CardDark, RoundedCornerShape(12.dp)).padding(14.dp),
                        verticalArrangement = Arrangement.spacedBy(8.dp)
                    ) {
                        Text("Risk-Gated Order Ticket", color = Color.White, fontWeight = FontWeight.Bold, fontSize = 15.sp)
                        OutlinedTextField(
                            value = ticker,
                            onValueChange = { ticker = it.uppercase() },
                            label = { Text("Symbol (AAPL, XAUUSD, EURUSD)") },
                            singleLine = true,
                            modifier = Modifier.fillMaxWidth()
                        )
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            OutlinedTextField(
                                value = quantity,
                                onValueChange = { quantity = it },
                                label = { Text("Max Qty / Lots") },
                                singleLine = true,
                                modifier = Modifier.weight(1f)
                            )
                            OutlinedTextField(
                                value = selectedWalletId,
                                onValueChange = { selectedWalletId = it.uppercase() },
                                label = { Text("Sub-Wallet") },
                                singleLine = true,
                                modifier = Modifier.weight(1f)
                            )
                        }
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            OutlinedTextField(
                                value = stopLoss,
                                onValueChange = { stopLoss = it },
                                label = { Text("Stop Loss (Required)") },
                                singleLine = true,
                                modifier = Modifier.weight(1f)
                            )
                            OutlinedTextField(
                                value = takeProfit,
                                onValueChange = { takeProfit = it },
                                label = { Text("Take Profit") },
                                singleLine = true,
                                modifier = Modifier.weight(1f)
                            )
                        }
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            OutlinedTextField(
                                value = refPrice,
                                onValueChange = { refPrice = it },
                                label = { Text("Ref Price (for sizing)") },
                                singleLine = true,
                                modifier = Modifier.weight(1f)
                            )
                            OutlinedTextField(
                                value = orderType,
                                onValueChange = { orderType = it.uppercase() },
                                label = { Text("MARKET/LIMIT") },
                                singleLine = true,
                                modifier = Modifier.weight(1f)
                            )
                        }
                        if (orderType == "LIMIT") {
                            OutlinedTextField(
                                value = limitPrice,
                                onValueChange = { limitPrice = it },
                                label = { Text("Limit Price") },
                                singleLine = true,
                                modifier = Modifier.fillMaxWidth()
                            )
                        }
                        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            Button(
                                onClick = {
                                    scope.launch {
                                        val res = client.placeOrder(
                                            OrderRequestDto(
                                                ticker = ticker,
                                                side = "BUY",
                                                type = orderType,
                                                quantity = quantity.toDoubleOrNull() ?: 1.0,
                                                subWalletId = selectedWalletId,
                                                referencePrice = refPrice.toDoubleOrNull(),
                                                limitPrice = limitPrice.toDoubleOrNull(),
                                                stopLoss = stopLoss.toDoubleOrNull(),
                                                takeProfit = takeProfit.toDoubleOrNull()
                                            )
                                        )
                                        statusMessage = if (res.success) "BUY [${res.status}]: ${res.orderId}" else "Blocked/Rejected: ${res.error}"
                                        refreshAll()
                                    }
                                },
                                colors = ButtonDefaults.buttonColors(containerColor = BullGreen),
                                modifier = Modifier.weight(1f)
                            ) { Text("BUY", fontWeight = FontWeight.Bold) }

                            Button(
                                onClick = {
                                    scope.launch {
                                        val res = client.placeOrder(
                                            OrderRequestDto(
                                                ticker = ticker,
                                                side = "SELL",
                                                type = orderType,
                                                quantity = quantity.toDoubleOrNull() ?: 1.0,
                                                subWalletId = selectedWalletId,
                                                referencePrice = refPrice.toDoubleOrNull(),
                                                limitPrice = limitPrice.toDoubleOrNull(),
                                                stopLoss = stopLoss.toDoubleOrNull(),
                                                takeProfit = takeProfit.toDoubleOrNull()
                                            )
                                        )
                                        statusMessage = if (res.success) "SELL [${res.status}]: ${res.orderId}" else "Blocked/Rejected: ${res.error}"
                                        refreshAll()
                                    }
                                },
                                colors = ButtonDefaults.buttonColors(containerColor = BearRed),
                                modifier = Modifier.weight(1f)
                            ) { Text("SELL", fontWeight = FontWeight.Bold) }
                        }
                    }
                }

                // Right Column: Summary, Sub-Wallets, Positions, Orders
                Column(
                    modifier = Modifier.weight(1f).fillMaxHeight(),
                    verticalArrangement = Arrangement.spacedBy(12.dp)
                ) {
                    // Status, Equity & Global Kill Switch
                    Column(
                        modifier = Modifier.fillMaxWidth().background(CardDark, RoundedCornerShape(12.dp)).padding(14.dp),
                        verticalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically
                        ) {
                            Text(statusMessage, color = Color.LightGray, fontSize = 13.sp)
                            Button(
                                onClick = {
                                    scope.launch {
                                        client.setKillSwitch(!killSwitch)
                                        refreshAll()
                                    }
                                },
                                colors = ButtonDefaults.buttonColors(
                                    containerColor = if (killSwitch) BearRed else Color(0xFF374151)
                                )
                            ) {
                                Text(
                                    if (killSwitch) "KILL SWITCH ACTIVE (RESUME)" else "EMERGENCY KILL SWITCH",
                                    fontWeight = FontWeight.Bold,
                                    fontSize = 11.sp
                                )
                            }
                        }
                        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                            MetricTile("Equity", "$${"%.2f".format(summary?.equity ?: 0.0)}")
                            MetricTile("Cash / Balance", "$${"%.2f".format(summary?.cash ?: 0.0)}")
                            MetricTile("Buying Power / Free Margin", "$${"%.2f".format(summary?.buyingPower ?: 0.0)}")
                            MetricTile("Margin Used", "$${"%.2f".format(summary?.marginUsed ?: 0.0)}")
                        }
                    }

                    // Ring-Fenced Sub-Wallets (Core-Satellite Guardrail)
                    Column(
                        modifier = Modifier.fillMaxWidth().background(CardDark, RoundedCornerShape(10.dp)).border(1.dp, BorderDark, RoundedCornerShape(10.dp)).padding(14.dp),
                        verticalArrangement = Arrangement.spacedBy(6.dp)
                    ) {
                        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
                            Text("Ring-Fenced Sub-Wallets • Funny Money Cap: ${satelliteCapPct}%", color = Color.White, fontWeight = FontWeight.Bold, fontSize = 14.sp, fontFamily = FontFamily.Monospace)
                            TextButton(onClick = {
                                scope.launch {
                                    client.resetSession()
                                    refreshAll()
                                }
                            }) { Text("Reset Session", color = AccentBlue, fontSize = 11.sp) }
                        }
                        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            wallets.forEach { w ->
                                Column(
                                    modifier = Modifier.weight(1f).background(BgDark, RoundedCornerShape(8.dp)).border(1.dp, BorderDark, RoundedCornerShape(8.dp)).padding(10.dp)
                                ) {
                                    Text(w.id, color = AccentBlue, fontWeight = FontWeight.Bold, fontSize = 11.sp, fontFamily = FontFamily.Monospace)
                                    Text("Alloc: ${w.allocationPct}% | Risk: ${w.maxRiskPerTradePct}%", color = Color.LightGray, fontSize = 11.sp, fontFamily = FontFamily.Monospace)
                                    Text("Losses: ${w.consecutiveLosses}/${w.maxConsecutiveLosses}", color = Color.Gray, fontSize = 10.sp, fontFamily = FontFamily.Monospace)
                                    Text(
                                        if (w.halted) "HALTED" else "ACTIVE (${w.currentOpenPositions}/${w.maxOpenPositions})",
                                        color = if (w.halted) BearRed else BullGreen,
                                        fontSize = 11.sp,
                                        fontWeight = FontWeight.SemiBold,
                                        fontFamily = FontFamily.Monospace
                                    )
                                }
                            }
                        }
                    }

                    // Global Market Regime Header Bar (QQQ, SPY, XAUUSD, BTC/USD)
                    Row(
                        modifier = Modifier.fillMaxWidth().background(CardDark, RoundedCornerShape(10.dp)).border(1.dp, BorderDark, RoundedCornerShape(10.dp)).padding(10.dp),
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        verticalAlignment = Alignment.CenterVertically
                    ) {
                        Text("GLOBAL REGIMES:", color = Color.Gray, fontSize = 11.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace)
                        listOf("QQQ", "SPY", "XAUUSD", "BTC/USD").forEach { anchor ->
                            val reg = benchmarkRegimes[anchor] ?: "PENDING"
                            val regColor = when {
                                reg.contains("DOWNTREND") -> BearRed
                                reg.contains("TRENDING") -> BullGreen
                                else -> AccentBlue
                            }
                            Row(
                                modifier = Modifier.background(BgDark, RoundedCornerShape(6.dp)).border(1.dp, BorderDark, RoundedCornerShape(6.dp)).padding(horizontal = 8.dp, vertical = 4.dp),
                                horizontalArrangement = Arrangement.spacedBy(4.dp)
                            ) {
                                Text(anchor, color = Color.White, fontSize = 11.sp, fontWeight = FontWeight.Bold, fontFamily = FontFamily.Monospace)
                                Text(reg.removePrefix("REGIME_"), color = regColor, fontSize = 10.sp, fontFamily = FontFamily.Monospace)
                            }
                        }
                    }

                    // Top-Charts Scanner (Regime + Strategy + RS + WFO + Risk)
                    Column(
                        modifier = Modifier.weight(1f).fillMaxWidth().background(CardDark, RoundedCornerShape(10.dp)).border(1.dp, BorderDark, RoundedCornerShape(10.dp)).padding(14.dp)
                    ) {
                        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
                            Text("Top-Charts Scanner (${topCharts.size}) ${if (lastScanUtc.isNotEmpty()) "• $lastScanUtc" else ""}", color = Color.White, fontWeight = FontWeight.Bold, fontSize = 14.sp, fontFamily = FontFamily.Monospace)
                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
                                OutlinedTextField(
                                    value = customWatchSymbol,
                                    onValueChange = { customWatchSymbol = it.uppercase() },
                                    placeholder = { Text("Add Symbol", fontSize = 10.sp) },
                                    singleLine = true,
                                    modifier = Modifier.width(110.dp).height(44.dp)
                                )
                                TextButton(onClick = {
                                    if (customWatchSymbol.isNotBlank()) {
                                        scope.launch {
                                            client.addToWatchlist(customWatchSymbol.trim())
                                            customWatchSymbol = ""
                                            refreshAll()
                                        }
                                    }
                                }) { Text("+ Watch", color = BullGreen, fontSize = 11.sp) }
                                TextButton(onClick = {
                                    scope.launch {
                                        val res = client.triggerScan()
                                        topCharts = res.results
                                        benchmarkRegimes = res.regimes
                                        lastScanUtc = res.lastScanUtc
                                    }
                                }) { Text("Scan Live Bars", color = AccentBlue, fontSize = 11.sp) }
                            }
                        }
                        Spacer(Modifier.height(6.dp))
                        // Asset-Class Filter Tabs
                        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                            listOf("ALL", "INDICES", "STOCKS", "GOLD & COMMODITIES", "FX", "CRYPTO", "BONDS").forEach { tab ->
                                FilterChip(
                                    selected = selectedAssetFilter == tab,
                                    onClick = { selectedAssetFilter = tab },
                                    label = { Text(tab, fontSize = 10.sp, fontFamily = FontFamily.Monospace) }
                                )
                            }
                        }
                        Spacer(Modifier.height(4.dp))
                        val filteredCharts = topCharts.filter { item ->
                            when (selectedAssetFilter) {
                                "INDICES" -> item.assetClass == "INDEX_ETF" || item.assetClass == "INDEX_CFD"
                                "STOCKS" -> item.assetClass == "EQUITY"
                                "GOLD & COMMODITIES" -> item.assetClass == "COMMODITY"
                                "FX" -> item.assetClass == "FOREX"
                                "CRYPTO" -> item.assetClass == "CRYPTO" || item.assetClass == "CRYPTO_EQUITY"
                                "BONDS" -> item.assetClass == "FIXED_INCOME"
                                else -> true
                            }
                        }
                        LazyColumn(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                            items(filteredCharts) { item ->
                                Row(
                                    modifier = Modifier.fillMaxWidth().background(BgDark, RoundedCornerShape(8.dp)).border(1.dp, BorderDark, RoundedCornerShape(8.dp)).padding(8.dp),
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    Column(modifier = Modifier.weight(1.3f)) {
                                        Text("${item.symbol} • ${item.side} [${item.assetClass}]", color = if (item.side == "BUY") BullGreen else if (item.side == "SELL") BearRed else Color.Gray, fontWeight = FontWeight.Bold, fontSize = 12.sp, fontFamily = FontFamily.Monospace)
                                        Text("${item.regime} | ${item.strategyId}", color = Color.Gray, fontSize = 10.sp, fontFamily = FontFamily.Monospace)
                                    }
                                    Text("Score: ${"%.0f".format(item.compositeScore)} | RS: ${"%.1f".format(item.relativeStrength)}%", color = Color.White, fontSize = 11.sp, fontFamily = FontFamily.Monospace, modifier = Modifier.weight(0.9f))
                                    Text("WFO: ${"%.2f".format(item.wfoSharpe)}SR", color = if (item.wfoPassed) BullGreen else Color.Gray, fontSize = 11.sp, fontFamily = FontFamily.Monospace, modifier = Modifier.weight(0.6f))
                                    TextButton(onClick = {
                                        ticker = item.symbol
                                        if (item.entryPrice > 0.0) refPrice = "%.4f".format(item.entryPrice)
                                        if (item.stopLoss > 0.0) stopLoss = "%.4f".format(item.stopLoss)
                                        if (item.takeProfit > 0.0) takeProfit = "%.4f".format(item.takeProfit)
                                        if (item.sizedQuantity > 0.0) quantity = "%.2f".format(item.sizedQuantity)
                                    }) { Text("Load", color = AccentBlue, fontSize = 11.sp) }
                                }
                            }
                        }
                    }

                    // Open Positions
                    Column(
                        modifier = Modifier.weight(1f).fillMaxWidth().background(CardDark, RoundedCornerShape(12.dp)).padding(14.dp)
                    ) {
                        Text("Open Positions (${positions.size})", color = Color.White, fontWeight = FontWeight.Bold, fontSize = 15.sp)
                        Spacer(Modifier.height(6.dp))
                        LazyColumn(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                            items(positions) { pos ->
                                Row(
                                    modifier = Modifier.fillMaxWidth().background(BgDark, RoundedCornerShape(8.dp)).padding(10.dp),
                                    horizontalArrangement = Arrangement.SpaceBetween,
                                    verticalAlignment = Alignment.CenterVertically
                                ) {
                                    Text("${pos.ticker} (${pos.side})", color = Color.White, fontWeight = FontWeight.SemiBold)
                                    Text("Qty: ${pos.quantity}", color = Color.LightGray, fontSize = 12.sp)
                                    Text("Avg: ${"%.4f".format(pos.averagePrice)}", color = Color.LightGray, fontSize = 12.sp)
                                    Text(
                                        "PnL: $${"%.2f".format(pos.unrealizedPnL)}",
                                        color = if (pos.unrealizedPnL >= 0) BullGreen else BearRed,
                                        fontWeight = FontWeight.Bold
                                    )
                                    TextButton(onClick = {
                                        scope.launch {
                                            client.closePosition(pos.ticker)
                                            refreshAll()
                                        }
                                    }) { Text("Close", color = BearRed) }
                                }
                            }
                        }
                    }

                    // Recent Orders
                    Column(
                        modifier = Modifier.weight(1f).fillMaxWidth().background(CardDark, RoundedCornerShape(12.dp)).padding(14.dp)
                    ) {
                        Text("Order Lifecycle (${orders.size})", color = Color.White, fontWeight = FontWeight.Bold, fontSize = 15.sp)
                        Spacer(Modifier.height(6.dp))
                        LazyColumn(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                            items(orders) { ord ->
                                Row(
                                    modifier = Modifier.fillMaxWidth().background(BgDark, RoundedCornerShape(8.dp)).padding(10.dp),
                                    horizontalArrangement = Arrangement.SpaceBetween
                                ) {
                                    Text("${ord.side.uppercase()} ${ord.quantity} ${ord.ticker}", color = Color.White, fontWeight = FontWeight.SemiBold)
                                    Text(ord.type.uppercase(), color = Color.Gray, fontSize = 12.sp)
                                    Text(ord.status.uppercase(), color = AccentBlue, fontSize = 12.sp)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (showAddDialog) {
        AddAccountDialog(
            onDismiss = { showAddDialog = false },
            onSave = { req ->
                scope.launch {
                    client.addAccount(req)
                    showAddDialog = false
                    refreshAll()
                }
            }
        )
    }
}

@Composable
private fun MetricTile(label: String, value: String) {
    Column {
        Text(label, color = Color.Gray, fontSize = 11.sp)
        Text(value, color = Color.White, fontWeight = FontWeight.Bold, fontSize = 17.sp, fontFamily = FontFamily.Monospace)
    }
}

@Composable
private fun AddAccountDialog(onDismiss: () -> Unit, onSave: (CreateAccountRequest) -> Unit) {
    var label by remember { mutableStateOf("My Trading Account") }
    var provider by remember { mutableStateOf("ALPACA_PAPER") }
    var apiKey by remember { mutableStateOf("") }
    var apiSecret by remember { mutableStateOf("") }
    var accountId by remember { mutableStateOf("") }

    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Add Broker Account") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedTextField(value = label, onValueChange = { label = it }, label = { Text("Account Label") })
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    listOf("ALPACA_PAPER", "ALPACA_LIVE", "METAAPI_MT4", "METAAPI_MT5", "MQL5_EA_BRIDGE_HOOK").forEach { prov ->
                        FilterChip(
                            selected = provider == prov,
                            onClick = { provider = prov },
                            label = { Text(if (prov == "MQL5_EA_BRIDGE_HOOK") "MT5 LOCAL EA (FREE)" else prov, fontSize = 10.sp) }
                        )
                    }
                }
                val isMeta = provider.startsWith("METAAPI")
                val isLocalEa = provider == "MQL5_EA_BRIDGE_HOOK"
                if (isLocalEa) {
                    Text(
                        "Attach mt5_bridge/AlgoEngineBridge.mq5 to your MT5 terminal and allow http://127.0.0.1:8080 in WebRequest.",
                        color = Color.LightGray,
                        fontSize = 11.sp
                    )
                } else {
                    OutlinedTextField(
                        value = apiKey,
                        onValueChange = { apiKey = it },
                        label = { Text(if (isMeta) "MetaApi Auth Token" else "Alpaca API Key ID") }
                    )
                    if (!isMeta) {
                        OutlinedTextField(value = apiSecret, onValueChange = { apiSecret = it }, label = { Text("Alpaca Secret Key") })
                    } else {
                        OutlinedTextField(value = accountId, onValueChange = { accountId = it }, label = { Text("MetaApi Account ID") })
                    }
                }
            }
        },
        confirmButton = {
            Button(onClick = {
                val isLive = provider == "ALPACA_LIVE"
                onSave(CreateAccountRequest(label, provider, isLive, apiKey, apiSecret, accountId))
            }) { Text("Save to Encrypted Vault") }
        },
        dismissButton = {
            TextButton(onClick = onDismiss) { Text("Cancel") }
        }
    )
}

fun main() {
    EngineProcessManager.ensureRunning(8080)
    application {
        Window(
            onCloseRequest = {
                EngineProcessManager.stop()
                exitApplication()
            },
            title = "Algo Trading Terminal (Standalone)",
            state = rememberWindowState(width = 1360.dp, height = 860.dp)
        ) {
            AlgoTerminalApp()
        }
    }
}
