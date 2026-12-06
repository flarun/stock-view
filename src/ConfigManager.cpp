#include "ConfigManager.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <keychain/keychain.h>
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <utility>
#include "Logger.h"

using json = nlohmann::json;

// JSON serializers for modular config
inline void to_json(json &j, const IndicatorConfig &c)
{
  j = json{{"type", static_cast<int>(c.type)}, {"period", c.period}, {"color", {c.color[0], c.color[1], c.color[2], c.color[3]}}};
}
inline void from_json(const json &j, IndicatorConfig &c)
{
  c.type = static_cast<IndicatorType>(j.at("type").get<int>());
  j.at("period").get_to(c.period);
  auto col = j.at("color").get<std::vector<float>>();
  if (col.size() == 4)
  {
    for (int i = 0; i < 4; ++i)
      c.color[i] = col[i];
  }
}

void ConfigManager::Load()
{
  std::ifstream file(m_configFilePath);
  if (file.is_open())
  {
    try
    {
      json j;
      file >> j;
      if (!j.is_object())
        throw std::runtime_error("settings document must be a JSON object");

      AppSettings loaded = m_settings;
      if (j.contains("chartStyle"))
      {
        const int value = j["chartStyle"].get<int>();
        if (value < static_cast<int>(ChartStyle::Line) || value > static_cast<int>(ChartStyle::Candlestick))
          throw std::runtime_error("invalid chart style");
        loaded.chartStyle = static_cast<ChartStyle>(value);
      }
      if (j.contains("theme"))
      {
        const int value = j["theme"].get<int>();
        if (value < static_cast<int>(AppTheme::Dark) || value > static_cast<int>(AppTheme::Nord))
          throw std::runtime_error("invalid application theme");
        loaded.theme = static_cast<AppTheme>(value);
      }
      if (j.contains("pollingIntervalMs"))
      {
        loaded.pollingIntervalMs = j["pollingIntervalMs"].get<int>();
        if (loaded.pollingIntervalMs < 250 || loaded.pollingIntervalMs > 60000)
          throw std::runtime_error("polling interval must be between 250 and 60000 ms");
      }
      if (j.contains("useLocalTime"))
        loaded.useLocalTime = j["useLocalTime"].get<bool>();
      if (j.contains("use24HourClock"))
        loaded.use24HourClock = j["use24HourClock"].get<bool>();
      if (j.contains("historyResolution"))
      {
        loaded.historyResolution = j["historyResolution"].get<std::string>();
        const std::vector<std::string> validResolutions = {"1", "5", "15", "30", "60", "D", "W", "M"};
        if (std::find(validResolutions.begin(), validResolutions.end(), loaded.historyResolution) == validResolutions.end())
          throw std::runtime_error("invalid history resolution");
      }
      if (j.contains("activeTickers"))
      {
        loaded.activeTickers = j["activeTickers"].get<std::vector<std::string>>();
        std::vector<std::string> uniqueTickers;
        for (auto &ticker : loaded.activeTickers)
        {
          std::transform(ticker.begin(), ticker.end(), ticker.begin(), [](unsigned char ch)
                         { return static_cast<char>(std::toupper(ch)); });
          if (!ticker.empty() && std::find(uniqueTickers.begin(), uniqueTickers.end(), ticker) == uniqueTickers.end())
            uniqueTickers.push_back(ticker);
        }
        loaded.activeTickers = std::move(uniqueTickers);
      }
      if (j.contains("indicators"))
        loaded.indicators = j["indicators"].get<std::unordered_map<std::string, std::vector<IndicatorConfig>>>();
      m_settings = std::move(loaded);
    }
    catch (const std::exception &e)
    {
      Logger::GetInstance().Log(std::string("[CONFIG ERROR] Settings were not loaded: ") + e.what());
    }
  }

  // --- SECURE KEYCHAIN LOAD ---
  keychain::Error err;
  std::string savedKey = keychain::getPassword("StockView", "finnhub_api", "default_user", err);
  if (!err)
  {
    m_settings.apiKey = savedKey;
  }
}

void ConfigManager::Save()
{
  json j;
  j["chartStyle"] = static_cast<int>(m_settings.chartStyle);
  j["theme"] = static_cast<int>(m_settings.theme);
  j["pollingIntervalMs"] = m_settings.pollingIntervalMs;
  j["useLocalTime"] = m_settings.useLocalTime;
  j["use24HourClock"] = m_settings.use24HourClock;
  j["historyResolution"] = m_settings.historyResolution;
  j["activeTickers"] = m_settings.activeTickers;
  j["indicators"] = m_settings.indicators;

  std::ofstream file(m_configFilePath);
  if (file.is_open())
  {
    file << j.dump(4);
  }

  // --- SECURE KEYCHAIN SAVE ---
  keychain::Error err;
  if (!m_settings.apiKey.empty())
  {
    keychain::setPassword("StockView", "finnhub_api", "default_user", m_settings.apiKey, err);
  }
  else
  {
    keychain::deletePassword("StockView", "finnhub_api", "default_user", err);
  }
}