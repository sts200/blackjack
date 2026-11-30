# Blackjack

A desktop blackjack game for Linux, written in C++17 with GTK4 (gtkmm) and SDL3.

![The blackjack table](docs/screenshot.jpg)

## Features

- 6-deck shoe, reshuffled between rounds once three quarters have been dealt
- Hit, stand, double down, split and surrender
- Animated dealing, hole-card flip and chip payouts
- Sound effects synthesised at start-up (no audio files)
- Basic strategy chart that highlights the play for your current hand
- Decision log beside the table: every move you make, the basic strategy move, and your match rate
- Hi-Lo card count (running count, true count, decks left) beside the table, hidden until you switch it on
- Up to 6 other players who play perfect basic strategy, so there are more cards to count
- Cards and decks left shown under the shoe
- Full keyboard control, including typed bets

## Rules

- Blackjack pays 3:2
- Dealer draws to 16 and stands on all 17s, including soft 17
- Double down on any first two cards, including after a split
- Split any pair (including any two 10-value cards) up to 4 hands; split aces get one card each and can't be split again
- Surrender: **late** by default; can be switched to early or off in the options menu (takes effect the next round)
- Players: just you by default; the options menu adds up to 6 bots (7 seats in all, from the next round). You sit in the middle seat and the bots take the seats nearest you. Play goes round the table from the dealer's left (the right of the screen). Bots bet $10 a hand with unlimited money, so only your balance moves
- You start with $1000; the minimum bet is $10. Run out of chips and press Enter or Space to restart: your balance goes back to $1000 and you place a new bet before dealing

## Building

You need a C++17 compiler, `make`, `pkg-config`, gtkmm 4 and SDL3. The tests also need GoogleTest.

On Arch Linux:

```sh
sudo pacman -S base-devel pkgconf gtkmm-4.0 sdl3 gtest
```

On other distributions, install the development packages for gtkmm 4.0, SDL3 and GoogleTest (names vary, for example `libgtkmm-4.0-dev`, `libsdl3-dev` and `libgtest-dev` on Debian/Ubuntu).

Then:

```sh
make          # build ./blackjack
make run      # build and start the game
make test     # build and run the unit tests
make clean    # remove build output
```

Run some of the tests by name with `make test T='Evaluate.*'`.

## Controls

The game is played with the keyboard:

| Key | Action |
|---|---|
| Space | Deal (or restart with $1000 once you're out of chips) |
| Enter | Hit during a hand; deal between rounds |
| H | Hit |
| Esc | Stand during a hand; take the bet off the table between rounds |
| D | Double down |
| S | Split |
| R | Surrender |
| Up / + | Raise the bet by $10 |
| Down / − | Lower the bet by $10 (down to no bet) |
| / | Type a bet amount, then Enter to place it or Esc to cancel |
| C | Show or hide the card count |
| M | Mute or unmute sound |

The two round buttons in the bottom-right corner open the **basic strategy chart** and the **options menu** (sound, surrender rule, number of players, reset balance, quit). Esc closes either one.

## Project layout

```
src/
  main.cpp        entry point
  model/          the rules: cards, hand values, the shoe and the game itself (no GUI code)
  audio/          SDL3 sound effects
  ui/             the window, table drawing, animation and menus
tests/            GoogleTest unit tests, mirroring src/
```

The tests cover only the GUI-free `model/` code, so they run without a display.
