#include "app/story/stories.hpp"

namespace snooker::story {

Story noName() {
    using enum Who;
    using enum GameRulesetType;
    return {
        .id = "noname",
        .title = "No Name",
        .hero = Dell,
        .games = "9-Ball",
        .pitch = "A new town, a new name. Then somebody writes all the names down.",
        .chapters = {
        {.title = "\"Sam\"",
         .scene = {
             {Nobody, "A hall behind a bus station. Someone who says the name is Sam has just lost the first rack, badly."},
             {Carlo, "Bad luck, Sam! Heads, you go on. Tails, you go home."},
             {Dell, "Heads it is. If I win, do I get your ticket for the night bus?"},
             {Carlo, "You can have it. You don't look as if you need it."},
             {Dell, "People say that a lot."},
         },
         .options = {{.bouts = {{.rival = Carlo, .skill = 0.05, .game = NineBall, .length = 3, .racks = {0, 1}, .board = text::Key("Sam")}},
              .after = {
                  {Carlo, "You could play like that all the time?"},
                  {Dell, "My bus is leaving."},
              }}}},
        {.title = "\"Robin\"",
         .scene = {
             {Nobody, "The next town. The hall is over a laundry, and the winner of the evening gets the bed in the back room."},
             {Rosa, "I run this place. I have seen every trick, so please don't."},
             {Dell, "No tricks. I break softly, that is all. I have a bad shoulder."},
             {Rosa, "Which one?"},
             {Dell, "The one I am holding."},
         },
         .options = {{.bouts = {{.rival = Rosa, .skill = 0.12, .game = NineBall, .length = 3, .breakPower = 0.5, .board = text::Key("Robin")}},
              .after = {
                  {Rosa, "The bed is yours, Robin. It was the other shoulder this morning."},
                  {Dell, "It moves."},
              }}}},
        {.title = "\"Alex\"",
         .scene = {
             {Jet, "Best of three, no waiting. What do I call you?"},
             {Dell, "Alex."},
             {Reporter, "Funny. Last week in the town by the river you were Robin."},
             {Dell, "I have that kind of face."},
             {Jet, "I don't care who you are. You are standing in front of my shot."},
         },
         .options = {{.bouts = {{.rival = Jet, .skill = 0.2, .game = NineBall, .length = 3, .board = text::Key("Alex")}},
              .after = {
                  {Jet, "Good match. Whoever you were."},
                  {Reporter, "Alex. With an x?"},
              }}}},
        {.title = "The list",
         .scene = {
             {Nobody, "In the morning the notebook lies open on the counter. Eleven towns. Eleven names. One handwriting."},
             {Reporter, "I am not the police. I just want to know why somebody this good loses on purpose."},
             {Dell, "Because of the one who taught me. They had a black cue. Someone won it, and I am looking for him."},
             {Reporter, "And he only plays people he has never heard of."},
             {Ostrow, "Are you two playing or talking? The last bus goes in ten minutes."},
         },
         .options = {{.label = text::Key("Run for the bus"),
              .before = {
                  {Nobody, "The bus is gone. When Dell comes back, the first rack has been given to Ostrow."},
                  {Ostrow, "You ran nicely. Now play."},
              },
              .bouts = {{.rival = Ostrow, .skill = 0.27, .game = NineBall, .length = 5, .racks = {0, 1}, .board = text::Key("Kim")}},
              .after = {
                  {Ostrow, "That was not somebody called Kim."},
                  {Reporter, "I only write down what I see."},
              }},
             {.label = text::Key("Stay and talk"),
              .before = {
                  {Dell, "Write what you like. But write it after this match."},
              },
              .bouts = {{.rival = Ostrow, .skill = 0.29, .game = NineBall, .length = 3, .board = text::Key("Kim")}},
              .after = {
                  {Reporter, "He is called the Locksmith. He plays once a year, in a town that is not in my book."},
                  {Dell, "Then your book needs one more page."},
              }}}},
        {.title = "Three names",
         .scene = {
             {Nobody, "The way to the Locksmith leads through one evening, and three people are already waiting there."},
             {Carlo, "Sam!"},
             {Rosa, "Robin."},
             {Jet, "Alex, wasn't it? Whatever. One rack each. All three of us, or it doesn't count."},
             {Dell, "That seems fair. Who wants to be first?"},
         },
         .options = {{.bouts = {{.rival = Carlo, .skill = 0.26, .game = NineBall, .length = 1, .board = text::Key("Sam")},
                        {.rival = Rosa, .skill = 0.28, .game = NineBall, .length = 1, .board = text::Key("Robin")},
                        {.rival = Jet, .skill = 0.3, .game = NineBall, .length = 1, .board = text::Key("Alex")}},
              .after = {
                  {Carlo, "I liked Sam best."},
                  {Rosa, "He plays under the old theatre, on Sunday. Tell him that you come from me. Then he will be careful."},
              }}}},
        {.title = "The big break",
         .scene = {
             {Nobody, "Under the old theatre there is one more door, and in front of it one more man."},
             {Brandt, "He plays nobody who can't beat me. That keeps his Sundays quiet."},
             {Dell, "And if I lose?"},
             {Brandt, "On purpose, or really?"},
             {Dell, "I don't think I could do it on purpose any more."},
         },
         .options = {{.bouts = {{.rival = Brandt, .skill = 0.44, .game = NineBall, .length = 5, .board = text::Key("Lou")}},
              .after = {
                  {Brandt, "The door sticks. You have to lift it a little."},
                  {Dell, "Thank you. That is the first honest advice in twelve towns."},
              }}}},
        {.title = "Dell Varga",
         .scene = {
             {Locksmith, "I collect cues of people who thought they were better. This black one is my best."},
             {Dell, "It belonged to the person who taught me to play."},
             {Locksmith, "What name shall I put on the board?"},
             {Nobody, "It is quiet for a while. In the last row somebody opens a notebook."},
             {Dell, "Dell Varga. With two l, and one g."},
         },
         .options = {{.bouts = {{.rival = Locksmith, .skill = 0.62, .game = NineBall, .length = 7}},
              .after = {
                  {Locksmith, "Take it. I never could play with it. It pulls a little to the left."},
                  {Dell, "No. That was always us."},
              }}}}},
        .endings = {{
            {.choice = "Keep the cue",
             .title = "Keep it",
             .scene = {
                 {Nobody, "A new town. A hall with six tables, and a board for the names."},
                 {Rosa, "I have closed the laundry for a week. I wanted to see this."},
                 {Dell, "See what?"},
                 {Nobody, "Dell takes the chalk and writes, large enough to be read from the street: Dell Varga."},
             }},
            {.choice = "Give it back to the town",
             .title = "Hang it up",
             .scene = {
                 {Nobody, "The first town, the hall behind the bus station. Over table two there is a nail in the wall. It has been empty for years."},
                 {Carlo, "Heads, it stays here. Tails, it stays here."},
                 {Reporter, "And what do I write under the picture?"},
                 {Dell, "The name of the one it belonged to. Not mine."},
             }}}},
        .prize = "ball:blank",
        .prizeTitle = "title:nobody"};
}

} // namespace snooker::story
