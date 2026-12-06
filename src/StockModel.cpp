#include "StockModel.h"
#include <algorithm> // Required for std::max and std::min
#include <cmath>     // Required for std::floor
#include <utility>

namespace
{
constexpr double BUCKET_SIZE = 5.0;

void RebuildCandles(StockData &data)
{
  data.candles.clear();
  for (size_t i = 0; i < data.prices.size() && i < data.timeAxis.size(); ++i)
  {
    const double price = data.prices[i];
    const double bucketStart = std::floor(data.timeAxis[i] / BUCKET_SIZE) * BUCKET_SIZE;
    if (data.candles.empty() || bucketStart > data.candles.back().time)
    {
      data.candles.push_back({bucketStart, price, price, price, price});
    }
    else
    {
      auto &candle = data.candles.back();
      candle.high = std::max(candle.high, price);
      candle.low = std::min(candle.low, price);
      candle.close = price;
    }
  }
}
}

void StockModel::AddPrice(const std::string &symbol, double price, double time)
{
  std::lock_guard<std::mutex> lock(m_mutex);

  auto &data = m_stocks[symbol];
  data.symbol = symbol;
  if (data.timeAxis.empty() || time >= data.timeAxis.back())
  {
    data.prices.push_back(price);
    data.timeAxis.push_back(time);
    const double bucketStart = std::floor(time / BUCKET_SIZE) * BUCKET_SIZE;
    if (data.candles.empty() || bucketStart > data.candles.back().time)
    {
      data.candles.push_back({bucketStart, price, price, price, price});
    }
    else
    {
      auto &candle = data.candles.back();
      candle.high = std::max(candle.high, price);
      candle.low = std::min(candle.low, price);
      candle.close = price;
    }
  }
  else
  {
    const auto position = std::upper_bound(data.timeAxis.begin(), data.timeAxis.end(), time);
    const auto index = static_cast<size_t>(position - data.timeAxis.begin());
    data.timeAxis.insert(position, time);
    data.prices.insert(data.prices.begin() + index, price);
    RebuildCandles(data);
  }
}

void StockModel::AddHistory(const std::string &symbol, const std::vector<double> &prices, const std::vector<double> &times)
{
  const size_t historySize = std::min(prices.size(), times.size());
  if (historySize == 0)
    return;

  std::lock_guard<std::mutex> lock(m_mutex);
  auto &data = m_stocks[symbol];
  data.symbol = symbol;

  std::vector<std::pair<double, double>> points;
  const size_t existingSize = std::min(data.prices.size(), data.timeAxis.size());
  points.reserve(existingSize + historySize);
  for (size_t i = 0; i < existingSize; ++i)
    points.emplace_back(data.timeAxis[i], data.prices[i]);
  for (size_t i = 0; i < historySize; ++i)
    points.emplace_back(times[i], prices[i]);

  std::stable_sort(points.begin(), points.end(), [](const auto &left, const auto &right)
                   { return left.first < right.first; });

  data.timeAxis.clear();
  data.prices.clear();
  data.timeAxis.reserve(points.size());
  data.prices.reserve(points.size());
  for (const auto &[time, pointPrice] : points)
  {
    data.timeAxis.push_back(time);
    data.prices.push_back(pointPrice);
  }
  RebuildCandles(data);
}

std::unordered_map<std::string, StockData> StockModel::GetStocks() const
{
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_stocks;
}

void StockModel::LoadFromHistory(const std::unordered_map<std::string, StockData> &historyData)
{
  std::lock_guard<std::mutex> lock(m_mutex);
  m_stocks = historyData;
}

void StockModel::RemoveStock(const std::string &symbol)
{
  std::lock_guard<std::mutex> lock(m_mutex);
  m_stocks.erase(symbol);
}