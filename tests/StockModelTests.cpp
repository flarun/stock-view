#include "StockModel.h"
#include <cstdlib>

namespace
{
void Require(bool condition)
{
  if (!condition)
    std::abort();
}
}

int main()
{
  StockModel model;
  model.AddPrice("ACME", 106.0, 106.0);
  model.AddPrice("ACME", 100.0, 100.0);
  model.AddHistory("ACME", {101.0, 104.0}, {101.0, 104.0});
  model.AddPrice("ACME", 110.0, 102.0);

  const auto stocks = model.GetStocks();
  const auto &data = stocks.at("ACME");
  Require(data.prices.size() == data.timeAxis.size());
  Require(data.prices.size() == 5);
  for (size_t i = 1; i < data.timeAxis.size(); ++i)
    Require(data.timeAxis[i - 1] <= data.timeAxis[i]);

  Require(data.timeAxis[0] == 100.0 && data.prices[0] == 100.0);
  Require(data.timeAxis[2] == 102.0 && data.prices[2] == 110.0);
  Require(data.candles.size() == 2);
  Require(data.candles[0].time == 100.0);
  Require(data.candles[0].open == 100.0);
  Require(data.candles[0].high == 110.0);
  Require(data.candles[0].low == 100.0);
  Require(data.candles[0].close == 104.0);
  Require(data.candles[1].time == 105.0);
  Require(data.candles[1].close == 106.0);
}
