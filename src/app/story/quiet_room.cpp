#include "app/story/stories.hpp"

namespace snooker::story {

Story quietRoom() {
    using enum Who;
    using enum GameRulesetType;
    using enum PocketSize;
    return {
        .id = "quiet",
        .title = "The Quiet Room",
        .hero = Juno,
        .games = "Snooker and Chinese 8-Ball",
        .pitch = "Eighteen, and already famous. Everybody has a plan for Juno. Nobody has asked Juno.",
        .chapters = {
        {.title = "Door closed",
         .scene = {
             {Nobody, "Behind the arena there is a room with one table and no window. On the door hangs a note: Do not disturb."},
             {Juno, "In here it is only me and twenty-two balls. They never ask how I feel."},
             {Coach, "Five minutes! There are people outside who would like a word."},
             {Juno, "I will come out when I have made twenty-five."},
             {Coach, "And if it takes all day?"},
             {Juno, "Then it was a good day."},
         },
         .options = {{.after = {
                  {Coach, "Twenty-five. I counted along, through the door."},
                  {Juno, "I know. You count louder than I play."},
              }}},
         .third = {Star::Kind::Break, 40},
         .alone = 25},
        {.title = "Who drives",
         .scene = {
             {Nobody, "The season begins two hundred kilometres away. In front of the house two cars are waiting."},
             {Coach, "In my car we talk about safety play. Two hours, no radio."},
             {Sponsor, "In mine there is a camera, and there are snacks. You only have to be yourself. More or less."},
             {Juno, "Who is playing against me?"},
             {Coach, "Hal Pottinger. He is nice. Don't let that fool you."},
         },
         .options = {{.label = text::Key("Drive with the coach"),
              .before = {
                  {Coach, "I drove a little slowly, to finish my thought. He has started without you: twenty points."},
              },
              .bouts = {{.rival = Hal, .skill = 0.06, .game = Snooker, .length = 1, .points = {0, 20}}},
              .after = {
                  {Hal, "I was winning! For four whole minutes."},
                  {Coach, "You see? Safety play."},
              }},
             {.label = text::Key("Drive with the sponsor"),
              .before = {
                  {Sponsor, "We play on the camera table. Small pockets, they look better. And twenty-five seconds a shot, please."},
              },
              .bouts = {{.rival = Hal, .skill = 0.06, .game = Snooker, .length = 1, .pockets = Club, .clock = 25}},
              .after = {
                  {Sponsor, "Wonderful! Could you win it again, and smile?"},
                  {Juno, "No."},
              }}},
         .third = {Star::Kind::Break, 20}},
        {.title = "Everybody's plan",
         .scene = {
             {Nobody, "Three people sit at the breakfast table, with three plans. Juno has toast."},
             {Sponsor, "A show match in Chinese 8-ball. Thirty seconds a shot, music in between. Young people like that."},
             {Coach, "That is not even your game."},
             {Parent, "Perhaps we could let the child finish the toast."},
             {Juno, "I'll play it. Then nobody has to talk to me for thirty seconds."},
         },
         .options = {{.bouts = {{.rival = Ruby, .skill = 0.16, .length = 3, .clock = 30}},
              .after = {
                  {Ruby, "At eighteen I also had three plans for breakfast. I ate them."},
                  {Juno, "Did that help?"},
                  {Ruby, "It was quiet afterwards."},
              }}}},
        {.title = "The empty chair",
         .scene = {
             {Nobody, "In the arena every player has a corner with two chairs. One is for the player."},
             {Juno, "I am allowed one person. The coach has a cold, and the sponsor has a meeting."},
             {Parent, "I could come. I don't understand the game. I would only sit there."},
             {Parent, "But my shift ends at six. You would have to wait for me."},
             {Quill, "I am in no hurry. The referee is."},
         },
         .options = {{.label = text::Key("Wait for your father"),
              .before = {
                  {Nobody, "He comes at ten past six, still in his work shoes. The first frame has gone to the professor."},
              },
              .bouts = {{.rival = Quill, .skill = 0.26, .game = Snooker, .length = 3, .racks = {0, 1}}},
              .after = {
                  {Parent, "I saw everything. Was it good?"},
                  {Juno, "It was very good."},
              }},
             {.label = text::Key("Leave the chair empty"),
              .before = {
                  {Quill, "Alone? Then we shall play by the clock. Thirty seconds, or we will both grow old here."},
              },
              .bouts = {{.rival = Quill, .skill = 0.26, .game = Snooker, .length = 3, .clock = 30}},
              .after = {
                  {Quill, "You looked at that chair nine times."},
                  {Juno, "You counted?"},
                  {Quill, "I had time."},
              }}},
         .third = {Star::Kind::Break, 20}},
        {.title = "The interview",
         .scene = {
             {Reporter, "One question only. What do you think about, just before you shoot?"},
             {Juno, "About the ball."},
             {Reporter, "And apart from that?"},
             {Ines, "Say something wild! I always tell them about my parrot. I don't have a parrot."},
             {Juno, "I think that it is quiet. And then somebody asks me something."},
         },
         .options = {{.bouts = {{.rival = Ines, .skill = 0.38, .game = Snooker, .length = 3}},
              .after = {
                  {Ines, "You should get a parrot."},
                  {Juno, "They talk."},
              }}},
         .third = {Star::Kind::CleanFrame, 1}},
        {.title = "Phone off",
         .scene = {
             {Nobody, "The evening before the semi-final. The phone on the table is ringing, and moving a little towards the edge."},
             {Sponsor, "The city wants a second show match! The organisers would give you the first rack for it. Only pick up when I call."},
             {Coach, "Or you switch it off, and sleep. The match is hard enough."},
             {Lin, "It is me you are playing. I am awake as well, if that helps."},
             {Juno, "It does, a little."},
         },
         .options = {{.label = text::Key("Switch it off"),
              .before = {
                  {Lin, "You look well. They have given us the table with the tight pockets, and all the time we want. Nearly."},
              },
              .bouts = {{.rival = Lin, .skill = 0.46, .length = 5, .pockets = Club, .clock = 45}},
              .after = {
                  {Lin, "No calls, no show. You just played."},
                  {Juno, "That is all I ever wanted to do."},
              }},
             {.label = text::Key("Leave it ringing"),
              .before = {
                  {Sponsor, "One rack is yours already! In return the clock is a little quicker: twenty seconds. It looks great."},
              },
              .bouts = {{.rival = Lin, .skill = 0.46, .length = 5, .clock = 20, .racks = {1, 0}}},
              .after = {
                  {Lin, "Your pocket was buzzing the whole time."},
                  {Juno, "I know. I tried to play in time with it."},
              }}}},
        {.title = "The quiet room",
         .scene = {
             {Nobody, "Before the final Juno sits in the room behind the arena. There is a knock, and nobody comes in."},
             {Okoro, "I only wanted to say that I used to hide in there, too. The third lamp flickers."},
             {Juno, "It still does. How did you get out?"},
             {Okoro, "I noticed that the table outside is the same one. Only with more chairs."},
             {Juno, "All right. I'm coming."},
         },
         .options = {{.bouts = {{.rival = Okoro, .skill = 0.64, .game = Snooker, .length = 5}},
              .after = {
                  {Okoro, "Did you hear them?"},
                  {Juno, "Who?"},
                  {Okoro, "Exactly."},
              }}},
         .third = {Star::Kind::Break, 20}}},
        .endings = {{
            {.choice = "Leave the door open",
             .title = "Leave the door open",
             .scene = {
                 {Nobody, "The note on the door is new. It says: Come in, but don't talk about pool."},
                 {Coach, "What do we talk about, then?"},
                 {Parent, "I have brought toast."},
                 {Juno, "Sit down. There are enough chairs."},
             }},
            {.choice = "Close it for a year",
             .title = "A year off",
             .scene = {
                 {Sponsor, "A whole year? What am I going to tell people?"},
                 {Juno, "That I am eighteen."},
                 {Coach, "And if you forget how to play?"},
                 {Juno, "Then I can learn it again. That was the best part."},
                 {Nobody, "Juno turns off the lamps, the third one last, and puts the key under the mat."},
             }}}},
        .prize = "background:quietroom",
        .prizeTitle = "title:donotdisturb"};
}

} // namespace snooker::story
