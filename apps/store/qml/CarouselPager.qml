import QtQuick
import Grassfield.Ui

// A carousel's pages as dashes on the horizon line (the hero, the story cards, a product's screenshots): Grassfield.Ui's
// HorizonPager (owner decision Q-53; docs/design-system.md section 12.22), the shown page's dash longer and in the horizon line's
// colour, told by its length too, never by colour alone (the UI audit of 2026-12-09, 5.12: round arrows over a card and the next
// card peeking in the margin were another store's form). A click or a tap on a dash shows its page; the keys stay with the
// carousel (Left, Right). Hidden with a single page.
HorizonPager {}
