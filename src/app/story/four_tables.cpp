#include "app/story/stories.hpp"

namespace snooker::story {

Story fourTables() {
    using enum Who;
    using enum PocketSize;
    return {
        .id = "four",
        .title = "Four Tables",
        .hero = Wen,
        .games = "Chinese 8-Ball",
        .pitch = "A repairer's grandchild has until New Year to save the hall above the ferry port.",
        .chapters = {
        {.title = "Closing time",
         .scene = {
             {Nobody, "The hall is above the ferry port. Four tables, one lamp over each."},
             {Wen, "Table three is level again. That makes two that are, and two that are not."},
             {Benny, "Then come here and finish this rack with me. My tea is still warm."},
             {Wen, "You said that an hour ago."},
             {Benny, "Four balls each, and the 8. The loser washes the cups."},
         },
         .options = {{.bouts = {{.rival = Benny, .skill = 0.0, .length = 1, .start = Start::FourEach}},
              .after = {
                  {Benny, "You play like your grandfather. Never in a hurry."},
                  {Wen, "He mends the tables. I only play on them."},
              }}}},
        {.title = "The porters",
         .scene = {
             {Nobody, "When the night ferry is in, the porters come up the stairs."},
             {Marlow, "Your grandfather mended this table with half a chair. It has not moved in nine years."},
             {Wen, "Please don't test it with your break."},
             {Marlow, "I break the way I carry. All of it at once."},
             {Wen, "Best of three, then. And mind the lamp."},
         },
         .options = {{.bouts = {{.rival = Marlow, .skill = 0.10, .length = 3}},
              .after = {
                  {Marlow, "You should play in the City Cup. All the porters say so."},
                  {Wen, "The porters say that to everyone who beats them."},
              }}},
         .third = {Star::Kind::Run, 5}},
        {.title = "Rent day",
         .scene = {
             {Landlord, "Four tables, two of them crooked. The new owner wants the keys on New Year's Day."},
             {Wen, "What new owner? Did you sell the building?"},
             {Landlord, "I sold the walls. The tables are yours. Take them where you like."},
             {Wen, "And if my name goes up on the City Cup board?"},
             {Landlord, "Then I might have a reason to wait. But first, show me."},
         },
         .options = {{.bouts = {{.rival = Landlord, .skill = 0.22, .length = 3}},
              .after = {
                  {Landlord, "My uncle's name is on that board. People still greet me for it."},
                  {Wen, "Then keep the keys until New Year."},
              }}}},
        {.title = "The good cloth",
         .scene = {
             {Nobody, "In the store room is one roll of tournament cloth. Grandfather has kept it for years."},
             {Fen, "Put it on table one. People would come to play on that. I would."},
             {Dominic, "Or sell it to me. Today. Tomorrow I will have changed my mind."},
             {Wen, "The Cup wants its entry fee on Friday. And the hall wants a good table."},
             {Wen, "One roll. It can only do one of the two."},
         },
         .options = {{.label = text::Key("Put it on table one"),
              .before = {
                  {Fen, "The league pays the fee for the best player of each hall. In this hall, that is still me."},
              },
              .bouts = {{.rival = Fen, .skill = 0.32, .length = 3, .pockets = Club}},
              .after = {
                  {Fen, "It is yours, then. The cloth, and the place in the Cup."},
                  {Wen, "The cloth stays here. That was the idea."},
              }},
             {.label = text::Key("Sell the roll"),
              .before = {
                  {Dominic, "Paid, packed and gone. And look who you have in the first round: me. You are late, by the way. One rack."},
              },
              .bouts = {{.rival = Dominic, .skill = 0.30, .length = 5, .racks = {0, 1}}},
              .after = {
                  {Dominic, "I should have played slower. Everybody tells me that."},
                  {Wen, "Look after the cloth."},
              }}}},
        {.title = "City Cup",
         .scene = {
             {Nobody, "The Cup is played in a school sports hall. The ferry is late, and so is Wen."},
             {Ruby, "You missed two racks. I won them against an empty chair."},
             {Wen, "There was fog. The ferry stood still for an hour."},
             {Ruby, "Best of seven, and I have two already. They told me not to be sorry."},
             {Wen, "Don't be. Whose break is it?"},
         },
         .options = {{.bouts = {{.rival = Ruby, .skill = 0.38, .length = 7, .racks = {0, 2}}},
              .after = {
                  {Ruby, "Next time I will wait for you. It would be easier."},
                  {Wen, "Next time I will take the early ferry."},
              }}}},
        {.title = "All night",
         .scene = {
             {Nobody, "The semi-final begins at eleven. At midnight the caretaker locks the school."},
             {Sable, "Twenty seconds a shot, says the referee. I have waited longer than that for a kettle."},
             {Wen, "They say you can wait all night for a mistake."},
             {Sable, "I can. The caretaker can't."},
             {Wen, "Then we both have to play tonight."},
         },
         .options = {{.bouts = {{.rival = Sable, .skill = 0.48, .length = 5, .clock = 20}},
              .after = {
                  {Sable, "Nobody has hurried me in thirty years. I did not enjoy it."},
                  {Wen, "You nearly won."},
              }}}},
        {.title = "New Year",
         .scene = {
             {Nobody, "The last day of the year. The school needs its floor back, so the final is moved: to a hall above the ferry port."},
             {Landlord, "There are people standing on the stairs. I have not seen that since my uncle."},
             {Mei, "I know this table. By the window it runs to the left."},
             {Wen, "It did. I mended it on Tuesday."},
             {Mei, "Then I have to think again. Give me a moment."},
         },
         .options = {{.bouts = {{.rival = Mei, .skill = 0.62, .length = 7}},
              .after = {
                  {Mei, "I was three balls ahead of you. You were one table ahead of me."},
                  {Landlord, "Somebody bring me the chalk. How do you write Qiao?"},
              }}}}},
        .endings = {{
            {.choice = "Stay and keep the hall",
             .title = "The lamp stays on",
             .scene = {
                 {Landlord, "The new owner will wait a year. He would like his name on the stairs, though."},
                 {Wen, "He can have the stairs. Table four needs a new leg."},
                 {Marlow, "I still have the other half of that chair."},
                 {Nobody, "Above the ferry port the lamp over table one stays on. On the board it says: Wen Qiao."},
             }},
            {.choice = "Go on tour",
             .title = "The morning ferry",
             .scene = {
                 {Nobody, "The morning ferry leaves at six. Wen has one bag and one cue."},
                 {Marlow, "We have the keys. Nobody will touch table one until you are back."},
                 {Wen, "Touch it. That's what it is for."},
                 {Nobody, "Behind the harbour four lamps go out, one after the other. In the evening they are on again."},
             }}}},
        .prize = "frame:brass",
        .prizeTitle = "title:keeper"};
}

} // namespace snooker::story
