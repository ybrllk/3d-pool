#include "app/story/stories.hpp"

namespace snooker::story {

Story newRules() {
    using enum Who;
    using enum GameRulesetType;
    using enum PocketSize;
    return {
        .id = "rules",
        .title = "New Rules",
        .hero = Kofi,
        .games = "9-Ball and Chinese 8-Ball",
        .pitch = "His tour has closed. In the new city they play other games, and all of them better than he does.",
        .chapters = {
        {.title = "Last stop",
         .scene = {
             {Nobody, "The last evening of the tour. In the corridor they are already taking down the posters."},
             {Jet, "Who wins tonight is champion for ever. There is no next year."},
             {Kofi, "That is the saddest nice thing anyone has told me."},
             {Jet, "What will you do afterwards?"},
             {Kofi, "A cousin of mine lives by the sea. He says there are more pool halls there than bakeries."},
         },
         .options = {{.bouts = {{.rival = Jet, .skill = 0.08, .game = NineBall, .length = 3}},
              .after = {
                  {Jet, "Champion for ever, then. Do you want the poster?"},
                  {Kofi, "Yes. Roll it up small."},
              }}}},
        {.title = "Wrong table",
         .scene = {
             {Nobody, "By the sea the halls are open until morning. Everybody plays, and nobody plays 9-ball."},
             {Dominic, "Solids or stripes? Quick, there are people waiting."},
             {Kofi, "Which is the lowest ball?"},
             {Dominic, "There is no lowest ball! You have seven of your own, then the 8. First rack to me, by the way. You hit one of mine."},
             {Kofi, "And the pockets, were they always this small?"},
         },
         .options = {{.bouts = {{.rival = Dominic, .skill = 0.12, .length = 3, .pockets = Club, .racks = {0, 1}}},
              .after = {
                  {Dominic, "Not bad for someone who can't count to seven."},
                  {Kofi, "I can count to nine. That was the trouble."},
              }}}},
        {.title = "Say it first",
         .scene = {
             {Fen, "You potted the 8 yesterday, and you were very happy. Why did nobody clap?"},
             {Kofi, "I have been wondering about that all night."},
             {Fen, "You did not say where. Here you say first where the 8 will go. Then you put it there."},
             {Kofi, "And if it falls into another pocket?"},
             {Fen, "Then you have done something very nice, for me."},
         },
         .options = {{.bouts = {{.rival = Fen, .skill = 0.18, .length = 3}},
              .after = {
                  {Fen, "You said it, and you did it. More people should live like that."},
                  {Kofi, "Corner pocket. I will dream of it."},
              }}}},
        {.title = "Two posters",
         .scene = {
             {Nobody, "Two posters hang next to each other at the bus stop. Two halls, two games, the same evening."},
             {Carlo, "Ours is almost your old game. Nine balls. Only here you play for points, not for racks."},
             {Marlow, "Ours is louder. Eight balls, best of five, and there is soup."},
             {Kofi, "Almost my old game. Or the new one, and soup."},
             {Carlo, "Shall I throw a coin for you?"},
         },
         .options = {{.label = text::Key("The points game"),
              .before = {
                  {Carlo, "Four points for a rack. More if you do it in style. First to fifteen."},
              },
              .bouts = {{.rival = Carlo, .skill = 0.26, .game = ChineseNineBall, .length = 15}},
              .after = {
                  {Carlo, "You did not even look at the coin."},
                  {Kofi, "I was busy adding up."},
              }},
             {.label = text::Key("The eights, and soup"),
              .before = {
                  {Marlow, "Sit down after, not before. My break shakes the soup."},
              },
              .bouts = {{.rival = Marlow, .skill = 0.26, .length = 5}},
              .after = {
                  {Marlow, "You play it as if you had grown up here."},
                  {Kofi, "I had good soup."},
              }}}},
        {.title = "Big Gold",
         .scene = {
             {Ostrow, "Ten points! Did you see that? Break, and then all of them, down to the last one."},
             {Kofi, "At home we called that a good rack. We did not get anything for it."},
             {Ostrow, "Here it is Big Gold, ten points. Small Gold is seven. An ordinary win is four."},
             {Kofi, "So someone who is far behind..."},
             {Ostrow, "...is one break away. That is why nobody goes home early."},
         },
         .options = {{.bouts = {{.rival = Ostrow, .skill = 0.36, .game = ChineseNineBall, .length = 20}},
              .after = {
                  {Ostrow, "Twenty points! You should put gold on your cue."},
                  {Kofi, "I have only just finished paying for the wood."},
              }}}},
        {.title = "Both halls",
         .scene = {
             {Nobody, "The two halls have joined up for one evening. There is a wall between them, and since this morning there is a door in it."},
             {Rosa, "On this side one rack of your old game. Lowest ball first."},
             {Mei, "On my side one rack of ours. And you say where the 8 goes."},
             {Kofi, "And in the doorway I have to change my head."},
             {Rosa, "Win both, or start again on this side. The door is open either way."},
         },
         .options = {{.bouts = {{.rival = Rosa, .skill = 0.36, .game = NineBall, .length = 1},
                        {.rival = Mei, .skill = 0.38, .length = 1}},
              .after = {
                  {Mei, "For one moment you looked for the lowest ball. I saw it."},
                  {Kofi, "I always will. But now I find mine as well."},
              }}}},
        {.title = "House rules",
         .scene = {
             {Nobody, "The city final. Kofi's cousin is selling lemonade outside, and tells everyone that they are related."},
             {Brandt, "They told me to watch out for the new one. That was months ago. When do you stop being new?"},
             {Kofi, "When I am given directions, and I already know the way."},
             {Brandt, "To thirty points, then. If I break well, you will be sitting for a long time."},
             {Kofi, "I know. I have brought soup."},
         },
         .options = {{.bouts = {{.rival = Brandt, .skill = 0.62, .game = ChineseNineBall, .length = 30}},
              .after = {
                  {Brandt, "Thirty. And I had the bigger break."},
                  {Kofi, "You did. I felt it in the soup."},
              }}}}},
        .endings = {{
            {.choice = "Stay by the sea",
             .title = "New address",
             .scene = {
                 {Fen, "You have been here for a year. Do you still have that poster?"},
                 {Kofi, "It hangs over my kitchen table. Next to the one for tonight."},
                 {Dominic, "There is somebody at table two who asks for the lowest ball. Can you talk to him?"},
                 {Nobody, "Kofi goes over, and holds up two fingers. Solids, or stripes?"},
             }},
            {.choice = "Bring the tour back",
             .title = "The old tour, again",
             .scene = {
                 {Kofi, "Eight towns, one bus, and three games. On every evening another one."},
                 {Jet, "That will never work. When does it start?"},
                 {Kofi, "On Friday. You are on the poster."},
                 {Nobody, "In the corridor they are putting up posters. At the bottom, in small letters: Next year again."},
             }}}},
        .prize = "ball:twosides",
        .prizeTitle = "title:localnow"};
}

} // namespace snooker::story
