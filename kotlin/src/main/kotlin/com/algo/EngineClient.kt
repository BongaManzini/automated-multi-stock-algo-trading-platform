package com.algo

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import kotlinx.serialization.Serializable
import kotlinx.serialization.encodeToString
import kotlinx.serialization.json.Json
import java.net.URI
import java.net.http.HttpClient
import java.net.http.HttpRequest
import java.net.http.HttpResponse
import java.time.Duration

@Serializable
data class BrokerAccountDto(
    val id: String = "",
    val label: String = "",
    val provider: String = "ALPACA_PAPER",
    val isLive: Boolean = false,
    val accountId: String = "",
    val baseUrl: String = "",
    val apiKeyMasked: String = ""
)

@Serializable
data class CreateAccountRequest(
    val label: String,
    val provider: String,
    val isLive: Boolean,
    val apiKey: String,
    val apiSecret: String = "",
    val accountId: String = "",
    val baseUrl: String = ""
)

@Serializable
data class AccountsListResponse(
    val activeId: String = "",
    val accounts: List<BrokerAccountDto> = emptyList()
)

@Serializable
data class AccountSummaryDto(
    val connected: Boolean = false,
    val provider: String = "",
    val accountNumber: String = "",
    val currency: String = "USD",
    val status: String = "",
    val cash: Double = 0.0,
    val equity: Double = 0.0,
    val buyingPower: Double = 0.0,
    val marginUsed: Double = 0.0,
    val isLive: Boolean = false,
    val error: String? = null
)

@Serializable
data class PositionDto(
    val ticker: String = "",
    val side: String = "LONG",
    val quantity: Double = 0.0,
    val averagePrice: Double = 0.0,
    val currentPrice: Double = 0.0,
    val unrealizedPnL: Double = 0.0,
    val marketValue: Double = 0.0
)

@Serializable
data class PositionsResponse(
    val positions: List<PositionDto> = emptyList()
)

@Serializable
data class SubWalletDto(
    val id: String = "",
    val name: String = "",
    val allocationPct: Double = 0.0,
    val maxRiskPerTradePct: Double = 0.5,
    val maxDailyLossPct: Double = 2.0,
    val maxOpenPositions: Int = 3,
    val currentOpenPositions: Int = 0,
    val dailyRealizedPnL: Double = 0.0,
    val consecutiveLosses: Int = 0,
    val maxConsecutiveLosses: Int = 3,
    val halted: Boolean = false,
    val haltReason: String? = null
)

@Serializable
data class RiskWalletsResponse(
    val killSwitch: Boolean = false,
    val satelliteCapPct: Double = 10.0,
    val wallets: List<SubWalletDto> = emptyList()
)

@Serializable
data class AuditRecordDto(
    val timestamp: String = "",
    val eventType: String = "",
    val symbol: String = "",
    val walletId: String = "",
    val status: String = "",
    val quantity: Double = 0.0,
    val frictionRatio: Double = 0.0,
    val reason: String = ""
)

@Serializable
data class TelemetryAuditResponse(
    val records: List<AuditRecordDto> = emptyList()
)

@Serializable
data class ScannerResultDto(
    val symbol: String = "",
    val assetClass: String = "EQUITY",
    val correlationGroup: String = "",
    val tier: Int = 2,
    val regime: String = "",
    val strategyId: String = "",
    val side: String = "HOLD",
    val entryPrice: Double = 0.0,
    val stopLoss: Double = 0.0,
    val takeProfit: Double = 0.0,
    val confidenceScore: Double = 0.0,
    val relativeStrength: Double = 0.0,
    val wfoExpectancy: Double = 0.0,
    val wfoSharpe: Double = 0.0,
    val wfoPassed: Boolean = false,
    val riskApproved: Boolean = false,
    val sizedQuantity: Double = 0.0,
    val compositeScore: Double = 0.0,
    val statusNote: String = ""
)

@Serializable
data class ScannerTopResponse(
    val lastScanUtc: String = "",
    val error: String? = null,
    val regimes: Map<String, String> = emptyMap(),
    val results: List<ScannerResultDto> = emptyList()
)

@Serializable
data class UniverseSymbolDto(
    val symbol: String = "",
    val name: String = "",
    val assetClass: String = "EQUITY",
    val preferredProvider: String = "ALPACA_PAPER",
    val benchmarkSymbol: String = "SPY",
    val correlationGroup: String = "",
    val tier: Int = 2,
    val enabled: Boolean = true
)

@Serializable
data class UniverseResponse(
    val symbols: List<UniverseSymbolDto> = emptyList()
)

@Serializable
data class OrderRequestDto(
    val ticker: String,
    val side: String,
    val type: String = "MARKET",
    val quantity: Double,
    val subWalletId: String = "SCALP_INTRADAY",
    val referencePrice: Double? = null,
    val limitPrice: Double? = null,
    val stopLoss: Double? = null,
    val takeProfit: Double? = null,
    val comment: String = "KotlinTerminal"
)

@Serializable
data class OrderResponseDto(
    val success: Boolean = false,
    val orderId: String = "",
    val ticker: String = "",
    val side: String = "",
    val type: String = "",
    val quantity: Double = 0.0,
    val filledQty: Double = 0.0,
    val price: Double = 0.0,
    val status: String = "",
    val createdAt: String = "",
    val latencyMs: Double = 0.0,
    val error: String? = null
)

@Serializable
data class OrdersResponse(
    val orders: List<OrderResponseDto> = emptyList()
)

class EngineClient(private val baseUrl: String = "http://127.0.0.1:8080") {
    private val http = HttpClient.newBuilder()
        .connectTimeout(Duration.ofSeconds(5))
        .build()

    private val json = Json {
        ignoreUnknownKeys = true
        encodeDefaults = true
    }

    private suspend fun request(method: String, path: String, body: String? = null): String =
        withContext(Dispatchers.IO) {
            val builder = HttpRequest.newBuilder()
                .uri(URI.create("$baseUrl$path"))
                .timeout(Duration.ofSeconds(15))
                .header("Content-Type", "application/json")

            when (method) {
                "GET" -> builder.GET()
                "DELETE" -> builder.DELETE()
                "POST" -> builder.POST(HttpRequest.BodyPublishers.ofString(body ?: "{}"))
                else -> builder.method(method, HttpRequest.BodyPublishers.ofString(body ?: ""))
            }

            val resp = http.send(builder.build(), HttpResponse.BodyHandlers.ofString())
            resp.body()
        }

    suspend fun listAccounts(): AccountsListResponse =
        json.decodeFromString(request("GET", "/accounts"))

    suspend fun addAccount(req: CreateAccountRequest): AccountsListResponse {
        request("POST", "/accounts", json.encodeToString(req))
        return listAccounts()
    }

    suspend fun setActiveAccount(id: String) {
        request("POST", "/accounts/active", """{"id":"$id"}""")
    }

    suspend fun deleteAccount(id: String) {
        request("DELETE", "/accounts/$id")
    }

    suspend fun getRiskWallets(): RiskWalletsResponse =
        json.decodeFromString(request("GET", "/risk/wallets"))

    suspend fun setKillSwitch(active: Boolean) {
        request("POST", "/api/engine/kill-switch", """{"active":$active}""")
    }

    suspend fun resetSession(walletId: String = "") {
        request("POST", "/risk/reset-session", """{"walletId":"$walletId"}""")
    }

    suspend fun getTelemetryAudit(): List<AuditRecordDto> =
        json.decodeFromString<TelemetryAuditResponse>(request("GET", "/telemetry/audit")).records

    suspend fun getTopCharts(): ScannerTopResponse =
        json.decodeFromString(request("GET", "/scanner/top"))

    suspend fun triggerScan(): ScannerTopResponse {
        request("POST", "/scanner/scan", "{}")
        return getTopCharts()
    }

    suspend fun addToWatchlist(symbol: String) {
        request("POST", "/scanner/watchlist", """{"symbols":["$symbol"]}""")
    }

    suspend fun toggleUniverseSymbol(symbol: String, enabled: Boolean) {
        request("POST", "/universe/toggle", """{"symbol":"$symbol","enabled":$enabled}""")
    }

    suspend fun getUniverse(): List<UniverseSymbolDto> =
        json.decodeFromString<UniverseResponse>(request("GET", "/universe")).symbols

    suspend fun getBrokerSummary(): AccountSummaryDto =
        json.decodeFromString(request("GET", "/broker/account"))

    suspend fun getPositions(): List<PositionDto> =
        json.decodeFromString<PositionsResponse>(request("GET", "/broker/positions")).positions

    suspend fun getOrders(): List<OrderResponseDto> =
        json.decodeFromString<OrdersResponse>(request("GET", "/broker/orders")).orders

    suspend fun placeOrder(order: OrderRequestDto): OrderResponseDto =
        json.decodeFromString(request("POST", "/broker/order", json.encodeToString(order)))

    suspend fun closePosition(symbol: String): Boolean {
        val body = request("DELETE", "/broker/positions/$symbol")
        return body.contains("\"success\":true")
    }
}
