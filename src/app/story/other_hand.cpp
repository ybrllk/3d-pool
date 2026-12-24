#include "app/story/stories.hpp"

namespace snooker::story {

Story otherHand() {
    using enum Who;
    return {
        .id = "hand",
        .title = "The Other Hand",
        .hero = Tomas,
        .games = "Chinese 8-Ball",
        .pitch = "A former champion has to learn again how soft a shot can be.",
        .chapters = {
        {.title = "The drawer",
         .scene = {
             {Nobody, "In the kitchen drawer, under the bills, lies a cue in three pieces. Tomas has not opened it for four years."},
             {Benny, "You came for tea. You may also hold a cue while you drink it."},
             {Tomas, "The wrist never healed. If I hit a ball hard, I feel it for a week."},
             {Benny, "Then don't hit it hard. Who said that you have to?"},
             {Tomas, "Everyone, for thirty years."},
         },
         .options = {{.bouts = {{.rival = Benny, .skill = 0.0, .length = 1, .power = 0.35, .rivalBreaks = true}},
              .after = {
                  {Benny, "I broke, you did the rest. I can live with that."},
                  {Tomas, "It hurts less than I remember."},
              }}}},
        {.title = "Soft hands",
         .scene = {
             {Fen, "I saw you in the final, years ago. You broke so hard that they changed the balls."},
             {Tomas, "You should have seen what it did to my arm."},
             {Fen, "I have never hit a ball hard in my life. And who is still playing?"},
             {Tomas, "Then teach me."},
             {Fen, "Best of three. Watch, and don't apologise to the balls."},
         },
         .options = {{.bouts = {{.rival = Fen, .skill = 0.08, .length = 3, .power = 0.45, .breakPower = 0.6}},
              .after = {
                  {Fen, "You see? They go in just the same. They only take longer to say goodbye."},
              }}}},
        {.title = "Doctor's orders",
         .scene = {
             {Tomas, "The doctor says nothing heavier than a kettle. I asked how heavy a cue is."},
             {Marlow, "And I say it's boring without a bang. Everybody down here wants to see your break."},
             {Tomas, "They will have to look at yours."},
             {Nobody, "Marlow breaks. In the café next door somebody drops a cup."},
             {Tomas, "Very nice. And now it is quiet, please."},
         },
         .options = {{.bouts = {{.rival = Marlow, .skill = 0.14, .length = 3, .power = 0.45, .breakPower = 0.6}},
              .after = {
                  {Marlow, "I could hardly hear your shots."},
                  {Tomas, "That is the idea."},
              }}}},
        {.title = "The strap",
         .scene = {
             {Nobody, "The strap has been on the wrist for four years. The skin under it is quite white."},
             {Tomas, "With it I can't hit hard. Without it I might forget that I shouldn't."},
             {Sable, "Take your time. I always do."},
             {Tomas, "You were at my last final. In the second row."},
             {Sable, "I was. You won it with that hand, and then you could not lift the cup."},
         },
         .options = {{.label = text::Key("Leave it on"),
              .before = {
                  {Tomas, "It stays on. I want to use this hand tomorrow as well."},
              },
              .bouts = {{.rival = Sable, .skill = 0.24, .length = 3, .power = 0.6, .breakPower = 0.6}},
              .after = {
                  {Sable, "You have become patient. It suits you, and it annoys me."},
              }},
             {.label = text::Key("Take it off"),
              .before = {
                  {Tomas, "Off with it. I would like to know."},
                  {Nobody, "The first break sounds like the old days. Then the arm has to rest, and the rack goes to Sable."},
              },
              .bouts = {{.rival = Sable, .skill = 0.24, .length = 5, .racks = {0, 1}}},
              .after = {
                  {Sable, "Does it hurt?"},
                  {Tomas, "Yes. But it is my hand again."},
              }}}},
        {.title = "The old hall",
         .scene = {
             {Nobody, "Tomas learned to play here. The tables are new, but the clock on the wall is still ten minutes fast."},
             {Mei, "I put your picture back on the wall. It was behind the fridge."},
             {Tomas, "I look very sure of myself in it."},
             {Mei, "You are smaller now, and you look at the table for longer. I think that is more dangerous."},
             {Tomas, "The doctor allows three quarters of my old shot. Let's see what is left in it."},
         },
         .options = {{.bouts = {{.rival = Mei, .skill = 0.36, .length = 5, .power = 0.75, .breakPower = 0.75}},
              .after = {
                  {Mei, "I had planned for the man in the picture."},
                  {Tomas, "He would have lost today."},
              }}}},
        {.title = "Full swing",
         .scene = {
             {Tomas, "The doctor has signed the paper. He wrote: carefully. He underlined it twice."},
             {Ruby, "Good. Nobody can tell me now that I won because of your wrist."},
             {Tomas, "You could also lose."},
             {Ruby, "I have thought about that. I decided against it."},
             {Nobody, "For the first time in four years Tomas pulls the cue back all the way."},
         },
         .options = {{.bouts = {{.rival = Ruby, .skill = 0.46, .length = 5}},
              .after = {
                  {Ruby, "That break! I felt it in my teeth."},
                  {Tomas, "And I feel it in the wrist. But it holds."},
              }}}},
        {.title = "The pupil",
         .scene = {
             {Nobody, "In the final stands someone who has never met Tomas, and who still knows him better than anyone."},
             {Lin, "I had no teacher. I had forty of your matches, on tape. I stopped them after every shot."},
             {Tomas, "Then you know what I will do next."},
             {Lin, "I know what you would have done. Then the tapes end."},
             {Tomas, "Yes. The good part was not on them."},
         },
         .options = {{.bouts = {{.rival = Lin, .skill = 0.62, .length = 7}},
              .after = {
                  {Lin, "That soft one along the rail. I have never seen you play that."},
                  {Tomas, "I learned it this year. From an aunt."},
              }}}}},
        .endings = {{
            {.choice = "One more season",
             .title = "One more season",
             .scene = {
                 {Benny, "So the cue does not go back into the drawer?"},
                 {Tomas, "The drawer is for the bills. The cue stands next to the door now."},
                 {Benny, "And the wrist?"},
                 {Tomas, "It gets one day off a week. That is more than I ever gave it."},
                 {Nobody, "In spring the list of the new season comes out. On it, between two very young names, stands: Tomas Rell."},
             }},
            {.choice = "Teach",
             .title = "The other hand",
             .scene = {
                 {Tomas, "This is the cue from the drawer. You know every shot it has played."},
                 {Lin, "I can't take that."},
                 {Tomas, "You can. But you will have to come on Tuesdays. I have a few that are not on the tapes."},
                 {Nobody, "On Tuesdays there are two at the table now. One plays. The other holds the strap, and says: softer."},
             }}}},
        .prize = "frame:mended",
        .prizeTitle = "title:secondwind"};
}

} // namespace snooker::story
