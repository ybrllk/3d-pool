#include "app/story/stories.hpp"

namespace snooker::story {

Story nightShift() {
    using enum Who;
    using enum GameRulesetType;
    using enum PocketSize;
    return {
        .id = "night",
        .title = "Night Shift",
        .hero = Odile,
        .games = "Snooker",
        .pitch = "A baker has half an hour at the table every morning, and more talent than time.",
        .chapters = {
        {.title = "Half an hour",
         .scene = {
             {Nobody, "Three in the morning. The ovens are heating up, and the snooker club next door is dark."},
             {Odile, "They leave me the key. In return they get the first bread of the day."},
             {Odile, "The dough needs thirty minutes. So do I."},
             {Nobody, "Nobody has ever seen her play. She counts her points out loud, in a whisper."},
             {Odile, "Twenty in one visit. Then I may put the bread in."},
         },
         .options = {{.after = {
                  {Nobody, "Someone is standing at the door with a cup in one hand."},
                  {Hal, "I only came for a bread roll. How long have you been doing this?"},
                  {Odile, "Six years. Half an hour at a time."},
              }}},
         .third = {Star::Kind::Break, 30},
         .alone = 20},
        {.title = "Wednesday league",
         .scene = {
             {Hal, "Our league plays on Wednesdays. One frame each. We are short of a player."},
             {Odile, "On Wednesdays I go to bed at seven in the evening."},
             {Hal, "Then I will play you at six. The others will come to watch. They think I made you up."},
             {Nobody, "Eleven people sit along the wall. To Odile it looks like a full stadium."},
             {Odile, "Do they have to look at me? Can't they look at the balls?"},
         },
         .options = {{.bouts = {{.rival = Hal, .skill = 0.04, .game = Snooker, .length = 1}},
              .after = {
                  {Hal, "Next Wednesday you play for us. I will sit on the wall and tell everyone I found you."},
                  {Odile, "You found a bread roll."},
              }}},
         .third = {Star::Kind::Break, 20}},
        {.title = "Flour on the cloth",
         .scene = {
             {Nobody, "The league's last match. Odile fell asleep on the bus, and her team mate has played the first half of the frame."},
             {Dora, "You are thirty points behind, and there are five reds left. We can also call it a day."},
             {Odile, "Is that flour on the cloth?"},
             {Dora, "It comes off your sleeves. It has been there since you walked in."},
             {Odile, "Then I am not too late. Which ball is on?"},
         },
         .options = {{.bouts = {{.rival = Dora, .skill = 0.10, .game = Snooker, .length = 1, .points = {0, 30}, .start = Start::FiveReds}},
              .after = {
                  {Dora, "I have lost to better players. But never to one who smelled of cinnamon."},
                  {Odile, "It is Friday. On Fridays we do cinnamon."},
              }}},
         .third = {Star::Kind::Break, 20}},
        {.title = "The early shift",
         .scene = {
             {Nobody, "A letter has come. The qualifying for the national championship begins with a match on Thursday, at four in the morning."},
             {Odile, "Four in the morning! That is when the bread comes out."},
             {Bram, "The hall is cheap at that hour. I play you, so I have to get up as well."},
             {Odile, "I can swap shifts with a colleague and come straight from work. Or take a week without pay."},
             {Odile, "Tired, or poor. Those are the two."},
         },
         .options = {{.label = text::Key("Swap shifts"),
              .before = {
                  {Bram, "You look tired. They are strict here: twenty-five seconds a shot."},
              },
              .bouts = {{.rival = Bram, .skill = 0.16, .game = Snooker, .length = 3, .clock = 25}},
              .after = {
                  {Bram, "You closed your eyes before the last black."},
                  {Odile, "Only one of them."},
              }},
             {.label = text::Key("Take the week off"),
              .before = {
                  {Odile, "I slept nine hours. I did not know that was possible."},
                  {Bram, "The only free table is the one with the tight pockets. Good morning, by the way."},
              },
              .bouts = {{.rival = Bram, .skill = 0.16, .game = Snooker, .length = 3, .pockets = Club}},
              .after = {
                  {Bram, "That table has sent stronger players home."},
                  {Odile, "I had a week. I used all of it."},
              }}},
         .third = {Star::Kind::Break, 20}},
        {.title = "Qualifying",
         .scene = {
             {Quill, "I have read about you. A baker. I should like to know how you hold your cue."},
             {Odile, "Like a rolling pin. Everybody asks."},
             {Quill, "I must warn you. I have never lost a match before lunch, because none of mine has ever ended before lunch."},
             {Nobody, "The professor puts the white behind the brown, sits down and opens a book."},
             {Odile, "I can wait. I spend my nights watching dough."},
         },
         .options = {{.bouts = {{.rival = Quill, .skill = 0.26, .game = Snooker, .length = 3}},
              .after = {
                  {Quill, "You did not hurry once. That is very rude of you."},
                  {Odile, "Have a bread roll. It is still warm."},
              }}},
         .third = {Star::Kind::Break, 20}},
        {.title = "The ovens are on",
         .scene = {
             {Nobody, "The semi-final runs late. It is past midnight, and in the bakery somebody has already lit the ovens."},
             {Ines, "They say you have to be somewhere at three."},
             {Odile, "I do. Three hundred rolls don't bake themselves."},
             {Ines, "I could play fast for you. Or very, very strangely."},
             {Odile, "Play as you like. Only don't be polite."},
         },
         .options = {{.bouts = {{.rival = Ines, .skill = 0.38, .game = Snooker, .length = 3}},
              .after = {
                  {Ines, "Go! Take my taxi, it is waiting outside. Win the final, and I want a cake."},
                  {Odile, "What kind of cake?"},
                  {Ines, "Surprise me. That is how I play, too."},
              }}},
         .third = {Star::Kind::CleanFrame, 1}},
        {.title = "Lights",
         .scene = {
             {Nobody, "The final is on television. The lamps are so bright that the balls have no shadows."},
             {Okoro, "The first time is loud. After that you only hear the balls."},
             {Odile, "Half my street is awake. They have put a television in the bakery window."},
             {Okoro, "Then who is baking?"},
             {Odile, "Hal. Please let us be quick."},
         },
         .options = {{.bouts = {{.rival = Okoro, .skill = 0.62, .game = Snooker, .length = 5}},
              .after = {
                  {Okoro, "Half an hour a day, for six years. I practise that much in a season."},
                  {Odile, "What do you do with the rest of your day?"},
              }}},
         .third = {Star::Kind::Break, 20}}},
        .endings = {{
            {.choice = "Play full time",
             .title = "Full time",
             .scene = {
                 {Odile, "I have given back my apron. They have framed it."},
                 {Hal, "Three hundred rolls, every night! Did you know that when you gave me the job?"},
                 {Odile, "You get used to it. Around the sixth year."},
                 {Nobody, "At ten in the morning Odile walks into the club. For the first time she sees it by daylight."},
             }},
            {.choice = "Stay a baker",
             .title = "Open at three",
             .scene = {
                 {Odile, "I know people who finish at three in the morning. Nurses, drivers, the man who cleans the station."},
                 {Hal, "And you want to open the club for them. At that hour."},
                 {Odile, "I have the key. And there is always warm bread."},
                 {Nobody, "At three in the morning there is light in the club. On the door it says: Open. Please wipe your hands."},
             }}}},
        .prize = "background:firstlight",
        .prizeTitle = "title:earlybird"};
}

} // namespace snooker::story
