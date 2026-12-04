#pragma once
#include <array>

#include "arb/types.hpp"

namespace arb {

class LevelBook {
public:
    void clear() {
        yes_bids_.fill(0);
        no_bids_.fill(0);
    }

    void set_yes_bid(int cents, int size) {
        if (cents >= 1 && cents <= 99) yes_bids_[cents] = size;
    }

    void set_no_bid(int cents, int size) {
        if (cents >= 1 && cents <= 99) no_bids_[cents] = size;
    }

    void add_yes_bid(int cents, int delta) {
        if (cents >= 1 && cents <= 99) yes_bids_[cents] = std::max(0, yes_bids_[cents] + delta);
    }

    void add_no_bid(int cents, int delta) {
        if (cents >= 1 && cents <= 99) no_bids_[cents] = std::max(0, no_bids_[cents] + delta);
    }

    TopOfBook top() const {
        TopOfBook t;
        for (int p = 99; p >= 1; --p)
            if (yes_bids_[p] > 0) {
                t.yes_bid = p;
                t.yes_bid_size = yes_bids_[p];
                break;
            }
        for (int p = 99; p >= 1; --p)
            if (no_bids_[p] > 0) {
                t.yes_ask = 100 - p;
                t.yes_ask_size = no_bids_[p];
                break;
            }
        return t;
    }

private:
    std::array<int, 100> yes_bids_{};
    std::array<int, 100> no_bids_{};
};

}
