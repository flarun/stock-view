#pragma once
#include <string>
#include <chrono>
#include <mutex>
#include <iostream>
#include <vector>
#include <memory>
#include <curl/curl.h>
#include <nlohmann/json.hpp>

#include "ConfigManager.h"
#include "Logger.h"

// --- Token Bucket Rate Limiter ---
class RateLimiter
{
public:
  RateLimiter(int capacity, float tokensPerSecond) : m_capacity(capacity), m_tokens(capacity), m_tokensPerSecond(tokensPerSecond)
  {
    m_lastRefill = std::chrono::steady_clock::now();
  }

  bool TryConsume()
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto now = std::chrono::steady_clock::now();
    float secondsPassed = std::chrono::duration<float>(now - m_lastRefill).count();
    m_tokens += secondsPassed * m_tokensPerSecond;
    if (m_tokens > m_capacity)
      m_tokens = m_capacity;
    m_lastRefill = now;
    if (m_tokens >= 1.0f)
    {
      m_tokens -= 1.0f;
      return true;
    }
    return false;
  }

private:
  int m_capacity;
  float m_tokens;
  float m_tokensPerSecond;
  std::chrono::steady_clock::time_point m_lastRefill;
  std::mutex m_mutex;
};

// Struct to hold historical batches
struct HistoryChunk
{
  std::vector<double> timestamps;
  std::vector<double> prices;
};

// --- Data Provider Interface ---
class IDataProvider
{
public:
  virtual ~IDataProvider() = default;
  virtual bool CanFetch() = 0;
  virtual double FetchPrice(const std::string &symbol) = 0;
  virtual HistoryChunk FetchHistory(const std::string &symbol, long long fromTime, long long toTime, const std::string &resolution) = 0;
};

// --- Finnhub Concrete Implementation ---
class FinnhubProvider : public IDataProvider
{
public:
  FinnhubProvider() : m_rateLimiter(60, 1.0f) {}

  bool CanFetch() override { return m_rateLimiter.TryConsume(); }

  double FetchPrice(const std::string &symbol) override
  {
    // Check the key BEFORE allocating the curl handle (avoids a leak)
    std::string apiKey = ConfigManager::GetInstance().GetSettings().apiKey;
    if (apiKey.empty())
      return -1.0;

    std::string response;
    std::string url = "https://finnhub.io/api/v1/quote?symbol=" + symbol + "&token=" + apiKey;
    if (!Perform(url, response))
      return -1.0;

    try
    {
      auto j = nlohmann::json::parse(response);
      return j["c"].get<double>();
    }
    catch (...)
    {
      return -1.0;
    }
  }

  HistoryChunk FetchHistory(const std::string &symbol, long long fromTime, long long toTime, const std::string &resolution) override
  {
    HistoryChunk chunk;

    std::string apiKey = ConfigManager::GetInstance().GetSettings().apiKey;
    if (apiKey.empty())
      return chunk;

    std::string response;
    std::string url = "https://finnhub.io/api/v1/stock/candle?symbol=" + symbol + "&resolution=" + resolution + "&from=" + std::to_string(fromTime) + "&to=" + std::to_string(toTime) + "&token=" + apiKey;
    if (!Perform(url, response))
      return chunk;

    try
    {
      if (!response.empty())
      {
        auto j = nlohmann::json::parse(response);
        // Check if Finnhub explicitly says the data is OK
        if (j.contains("s") && j["s"] == "ok")
        {
          chunk.prices = j["c"].get<std::vector<double>>();
          chunk.timestamps = j["t"].get<std::vector<double>>();
        }
        else
        {
          // Tell the console EXACTLY what Finnhub said
          Logger::GetInstance().Log("[API RESPONSE] " + response);
        }
      }
    }
    catch (...)
    {
      Logger::GetInstance().Log("[ERROR] Failed to parse JSON. Raw: " + response);
    }
    return chunk;
  }

private:
  // Shared GET helper: always cleans up the curl handle
  bool Perform(const std::string &url, std::string &response)
  {
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(curl_easy_init(), &curl_easy_cleanup);
    if (!curl)
      return false;

    curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, WriteCallback);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYPEER, 1L);
    // Use the OS certificate store (fixes SSL failures on Windows) without disabling verification
    curl_easy_setopt(curl.get(), CURLOPT_SSL_OPTIONS, CURLSSLOPT_NATIVE_CA);
    curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT, 8L);
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);

    const CURLcode res = curl_easy_perform(curl.get());
    long responseCode = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &responseCode);

    if (res != CURLE_OK)
    {
      Logger::GetInstance().Log(std::string("[ERROR] CURL Network failure: ") + curl_easy_strerror(res));
      return false;
    }
    if (responseCode < 200 || responseCode >= 300)
    {
      Logger::GetInstance().Log("[ERROR] Finnhub returned HTTP status " + std::to_string(responseCode) + ".");
      return false;
    }
    return true;
  }

  static size_t WriteCallback(void *contents, size_t size, size_t nmemb, void *userp)
  {
    ((std::string *)userp)->append((char *)contents, size * nmemb);
    return size * nmemb;
  }
  RateLimiter m_rateLimiter;
};