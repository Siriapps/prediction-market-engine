# Study guide

Rewrite `FlatBook::add` and `cancel` yourself from an empty file. The tests will tell you when it's right. Then answer these out loud.

**Order book**
1. A buy for 18 at 53 cents arrives. There are 10 and 5 for sale at 52, and 20 at 53. Which trades happen, at what prices?
2. Why does the trade use the resting order's price, not the new order's?
3. Why integer ticks instead of `double`?
4. What does cancel cost in each version, and why?

**Speed**
5. What are the three changes in version 2? Which matters most? Turn one off and measure.
6. Why does the array trick work here but not for a stock?
7. Why report p99 and not only the average?
8. Two versions agree on 2 million random operations. What kind of bug would that still miss?

**Trading**
9. Bitcoin is $50 above the strike with 60 seconds left. What else do you need to estimate the chance of "Up"?
10. The fee is 0.07 x price x (1 - price). At which price is it highest, and what is it there?
11. What does a Brier score of 0.25 mean?
12. Twenty markets, 60 samples each. Why is that 20 results and not 1,200?

**Good first change of your own:** estimate the gap between Gemini's price and the settlement index from settled markets, subtract it in the model, and compare the Brier scores before and after. Fit it on earlier markets and test on later ones.
