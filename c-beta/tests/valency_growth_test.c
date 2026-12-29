/* SPDX-License-Identifier: Apache-2.0 */
#include "../src/chat_hds_valency.h"

typedef struct {
    const char *body, *question, *answer, *proof;
    bool polar;
} Case;

/* Each expected span is written independently of the frame catalogue.
 * These are invented source assertions, not fact records or benchmark cases. */
#define WH(B,Q,A) {B,Q,A,B,false}
#define SOURCE(B,Q,A,P) {B,Q,A,P,false}
#define POLAR(B,Q,A) {B,Q,A,B,true}
#define ABSENT(B,Q) {B,Q,NULL,NULL,false}

static const Case attachment[] = {
    WH("Iona attached the panel to the shelf.", "What did Iona attach the panel to?", "the shelf"),
    WH("Iona attached the panel to the shelf.", "What did Iona attach to the shelf?", "the panel"),
    WH("Iona attached the panel to the shelf.", "Who attached the panel to the shelf?", "Iona"),
    WH("Iona attached the panel to the shelf.", "To what did Iona attach the panel?", "the shelf"),
    WH("The panel was attached to the shelf by Iona.", "What did Iona attach the panel to?", "the shelf"),
    WH("The panel was attached by Iona to the shelf.", "What was attached to the shelf by Iona?", "The panel"),
    WH("The boxes were fastened to the pallet by Rina.", "What did Rina fasten to the pallet?", "The boxes"),
    WH("Garen fixes the hinge to the lid.", "What does Garen fix the hinge to?", "the lid"),
    WH("Ada joined the flange to the pipe.", "What did Ada join the flange to?", "the pipe"),
    WH("Tomas linked the rods to the supports.", "What did Tomas link to the supports?", "the rods"),
    WH("Evan coupled the motor to the pump.", "What did Evan couple the motor to?", "the pump"),
    WH("Nira connected the cable to the terminal.", "What did Nira connect to the terminal?", "the cable"),
    WH("Maro screwed the bracket to the board.", "What did Maro screw the bracket to?", "the board"),
    WH("The workers bolt the base to the floor.", "What do the workers bolt the base to?", "the floor"),
    WH("Kito welded the flange to the pipe.", "What did Kito weld the flange to?", "the pipe"),
    WH("Lora brazed the plate to the frame.", "What did Lora braze to the frame?", "the plate"),
    WH("Arin soldered the lead to the pad.", "What did Arin solder the lead to?", "the pad"),
    WH("The cups were clamped to the table by Olin.", "What did Olin clamp to the table?", "The cups"),
    WH("Mira tapes the label to the carton.", "What does Mira tape to the carton?", "the label"),
    WH("Rina adhered the foil to the panel.", "What did Rina adhere the foil to?", "the panel"),
    WH("Durin glued the tile to the board.", "What did Durin glue to the board?", "the tile"),
    WH("Ida pinned the note to the curtain.", "What did Ida pin the note to?", "the curtain"),
    WH("Tovin nailed the strip to the wall.", "What did Tovin nail to the wall?", "the strip"),
    WH("Senna stitched the lining to the sleeve.", "What did Senna stitch the lining to?", "the sleeve"),
    WH("Rul tied the ribbon to the handle.", "What did Rul tie the ribbon to?", "the handle"),
    WH("The crew moored the boat to the dock.", "What did the crew moor to the dock?", "the boat"),
    WH("The crew anchored the pontoon to the pier.", "What did the crew anchor the pontoon to?", "the pier"),
    WH("Mave secured the cover to the housing.", "What did Mave secure to the housing?", "the cover"),
    WH("Aro suspended the lamp from the ceiling.", "What did Aro suspend the lamp from?", "the ceiling"),
    WH("Iona hung the lantern from the beam.", "What did Iona hang from the beam?", "the lantern"),
    WH("Olin unplugged the cord from the outlet.", "What did Olin unplug the cord from?", "the outlet"),
    WH("Lira disconnects the hose from the valve.", "What does Lira disconnect from the valve?", "the hose"),
    WH("Yuna unfastened the strap from the buckle.", "What did Yuna unfasten the strap from?", "the buckle"),
    WH("Kito untied the ribbon from the handle.", "What did Kito untie from the handle?", "the ribbon"),
    WH("Neris routed the cable through the conduit.", "What did Neris route the cable through?", "the conduit"),
    WH("Neris routed the cable through the conduit.", "Through what did Neris route the cable?", "the conduit"),
    WH("Doran threaded the string through the loop.", "What did Doran thread through the loop?", "the string"),
    WH("Aro channeled runoff through the culvert.", "Where did Aro channel runoff?", "the culvert"),
    WH("Aro channelled runoff through the culvert.", "Where did Aro channel runoff?", "the culvert"),
    SOURCE("Neris routed the cable through the conduit. Lira routed the hose through the duct.",
           "What did Lira route through the duct?", "the hose", "Lira routed the hose through the duct."),
    POLAR("Rina glued the tile to the board.", "Did Rina glue the tile to the board?", "一致"),
    POLAR("Rina did not glue the tile to the board.", "Did Rina glue the tile to the board?", "反証"),
    POLAR("Rina does not glue the tile to the board.", "Does Rina glue the tile to the board?", "反証"),
    ABSENT("Rina did not glue the tile to the board.", "What did Rina glue the tile to?"),
    ABSENT("Rina might glue the tile to the board.", "What did Rina glue the tile to?"),
    ABSENT("Rina glued the tile to the board.", "What does Rina glue the tile to?"),
    ABSENT("Rina glued the tile to the board.", "What did Rina glue the shelf to?"),
    ABSENT("Rina glued the tile to the board.", "What did Rina glue the board to?"),
    ABSENT("Rina glued the tile to the board.", "What did Rina glue the tile with?"),
    ABSENT("Rina glued the tile to the board. Rina glued the tile to the wall.", "What did Rina glue the tile to?"),
    ABSENT("Rina glued the tile to the board. Rina did not glue the tile to the board.", "Did Rina glue the tile to the board?"),
    ABSENT("Rina glued the tile to the board. Rina did not glue the tile to the board.", "What did Rina glue the tile to?"),
    ABSENT("Rina did not glue the tile to the board. Rina glued the tile to the board.", "What did Rina glue the tile to?"),
    ABSENT("Rina glued the tile to the board. Rina didn't glue the tile to the board.",
           "What did Rina glue the tile to?"),
    ABSENT("Rina glued the tile to the board. Rina didn’t glue the tile to the board.",
           "What did Rina glue the tile to?"),
    SOURCE("Rina glued the tile to the board. Rina did not glue the tile to the wall.",
           "What did Rina glue the tile to?", "the board", "Rina glued the tile to the board."),
    ABSENT("If Rina glued the tile to the board.", "What did Rina glue the tile to?"),
    ABSENT("Rina glued the tile.", "What did Rina glue the tile to?"),
    ABSENT("Rina glued the tile to the board or the wall.", "What did Rina glue the tile to?"),
    WH("Mira affixed the label to the crate.", "What did Mira affix the label to?", "the crate"),
    WH("The bracket was riveted to the plate by Lio.", "What did Lio rivet to the plate?", "The bracket"),
    WH("Jora straps the case to the cart.", "What does Jora strap the case to?", "the cart"),
    WH("Tala lashed the mast to the beam.", "Who lashed the mast to the beam?", "Tala"),
    WH("The keeper tethered the pony to the post.", "What did the keeper tether the pony to?", "the post"),
    WH("Lio embedded the tile in the clay.", "What did Lio embed the tile in?", "the clay"),
    WH("Mira fed the cord through the sleeve.", "What did Mira feed through the sleeve?", "the cord"),
    WH("Tala piped the water through the hose.", "What did Tala pipe the water through?", "the hose"),
    WH("Jora funneled the grain through the chute.", "What did Jora funnel the grain through?", "the chute"),
    WH("Jora funnelled the grain through the chute.", "What did Jora funnel through the chute?", "the grain"),
    WH("Mira pumps the liquid through the filter.", "What does Mira pump the liquid through?", "the filter"),
    WH("Lio siphoned the water from the tank.", "What did Lio siphon the water from?", "the tank"),
    ABSENT("Mira might affix the label to the crate.", "What did Mira affix the label to?"),
    ABSENT("Mira affixed the label to the crate. Mira did not affix the label to the crate.", "What did Mira affix the label to?"),
    WH("Mira crimped the terminal to the wire.", "What did Mira crimp the terminal to?", "the wire"),
    WH("Mira crimps the terminal to the wire.", "What does Mira crimp the terminal to?", "the wire"),
    WH("Lio stapled the notice to the board.", "What did Lio staple the notice to?", "the board"),
    WH("Lio staples the notice to the board.", "What does Lio staple the notice to?", "the board"),
    WH("Tala clipped the tag to the bag.", "What did Tala clip the tag to?", "the bag"),
    WH("Tala clips the tag to the bag.", "What does Tala clip the tag to?", "the bag"),
    WH("Jora hooked the rope to the ring.", "What did Jora hook the rope to?", "the ring"),
    WH("Jora hooks the rope to the ring.", "What does Jora hook the rope to?", "the ring"),
    WH("Neris latched the gate to the post.", "What did Neris latch the gate to?", "the post"),
    WH("Neris latches the gate to the post.", "What does Neris latch the gate to?", "the post"),
    WH("Iona cemented the tile to the wall.", "What did Iona cement the tile to?", "the wall"),
    WH("Iona cements the tile to the wall.", "What does Iona cement the tile to?", "the wall"),
    ABSENT("Mira did not crimp the terminal to the wire.", "What did Mira crimp the terminal to?"),
    ABSENT("Mira might crimp the terminal to the wire.", "What did Mira crimp the terminal to?"),
    WH("Mira spliced the wire to the cable.", "What did Mira splice the wire to?", "the cable"),
    WH("Mira splices the wire to the cable.", "What does Mira splice the wire to?", "the cable"),
    ABSENT("Mira did not splice the wire to the cable.", "What did Mira splice the wire to?"),
    ABSENT("Mira spliced the wire to the cable. Mira did not splice the wire to the cable.", "What did Mira splice the wire to?"),
    POLAR("Mira did not splice the wire to the cable.", "Did Mira splice the wire to the cable?", "反証"),
    ABSENT("Mira might splice the wire to the cable.", "What did Mira splice the wire to?"),
    WH("Lio sutured the fabric to the lining.", "What did Lio suture the fabric to?", "the lining"),
    WH("Lio sutures the fabric to the lining.", "What does Lio suture the fabric to?", "the lining"),
    WH("Tala wedged the block into the gap.", "What did Tala wedge the block into?", "the gap"),
    WH("Tala wedges the block into the gap.", "What does Tala wedge the block into?", "the gap"),
    WH("Jora unhooked the strap from the ring.", "What did Jora unhook the strap from?", "the ring"),
    WH("Jora unhooks the strap from the ring.", "What does Jora unhook the strap from?", "the ring"),
    WH("Neris unclipped the badge from the pocket.", "What did Neris unclip the badge from?", "the pocket"),
    WH("Neris unclips the badge from the pocket.", "What does Neris unclip the badge from?", "the pocket"),
    WH("Iona unbolted the plate from the bracket.", "What did Iona unbolt the plate from?", "the bracket"),
    WH("Iona unbolts the plate from the bracket.", "What does Iona unbolt the plate from?", "the bracket"),
    WH("Mira unscrewed the cap from the bottle.", "What did Mira unscrew the cap from?", "the bottle"),
    WH("Mira unscrews the cap from the bottle.", "What does Mira unscrew the cap from?", "the bottle"),
    WH("Lio unpinned the note from the board.", "What did Lio unpin the note from?", "the board"),
    WH("Lio unpins the note from the board.", "What does Lio unpin the note from?", "the board"),
    WH("Nora peeled the label from the jar.", "What did Nora peel the label from?", "the jar"),
    WH("Tala peels the sticker from the envelope.", "What does Tala peel from the envelope?", "the sticker"),
    WH("Mira plucked the feather from the hat.", "What did Mira pluck the feather from?", "the hat"),
    WH("Lio plucks the thread from the cloth.", "What does Lio pluck from the cloth?", "the thread"),
    WH("Jora tucked the note into the folder.", "What did Jora tuck the note into?", "the folder"),
    WH("Nora tucks the scarf into the bag.", "What does Nora tuck into the bag?", "the scarf"),
    WH("Tala encased the sample in resin.", "What did Tala encase the sample in?", "resin"),
    WH("Mira encases the bead in glass.", "What does Mira encase in glass?", "the bead"),
    WH("Lio wrapped the ribbon around the spool.", "What did Lio wrap the ribbon around?", "the spool"),
    WH("Nora wraps the cloth around the vase.", "What does Nora wrap around the vase?", "the cloth"),
    WH("Mira uncoupled the cart from the wagon.", "What did Mira uncouple the cart from?", "the wagon"),
    WH("Tala uncouples the shaft from the motor.", "What does Tala uncouple from the motor?", "the shaft"),
    WH("Jora unwrapped the paper from the parcel.", "What did Jora unwrap the paper from?", "the parcel"),
    WH("Mira unwraps the cloth from the bowl.", "What does Mira unwrap from the bowl?", "the cloth"),
    WH("Lio unstrapped the box from the trolley.", "What did Lio unstrap the box from?", "the trolley"),
    WH("Nora unstraps the bag from the rack.", "What does Nora unstrap from the rack?", "the bag"),
    ABSENT("Nora did not peel the label from the jar.", "What did Nora peel the label from?"),
    ABSENT("Nora peeled the label from the jar. Nora did not peel the label from the jar.", "What did Nora peel the label from?"),
    ABSENT("Nora might peel the label from the jar.", "What did Nora peel the label from?"),
    POLAR("Nora did not peel the label from the jar.", "Did Nora peel the label from the jar?", "反証"),
    WH("Nora slung the hammock from the beam.", "What did Nora sling the hammock from?", "the beam"),
    WH("Nora slings the hammock from the beam.", "What does Nora sling the hammock from?", "the beam"),
    ABSENT("Nora did not sling the hammock from the beam.", "What did Nora sling the hammock from?"),
    ABSENT("Nora slung the hammock from the beam. Nora did not sling the hammock from the beam.", "What did Nora sling the hammock from?"),
    POLAR("Nora did not sling the hammock from the beam.", "Did Nora sling the hammock from the beam?", "反証"),
    ABSENT("Nora might sling the hammock from the beam.", "What did Nora sling the hammock from?"),
    WH("Nora slung the hammock from the beam.", "What did Nora sling from the beam?", "the hammock"),
    WH("Lio snapped the cover onto the rim.", "What did Lio snap the cover onto?", "the rim"),
    WH("Lio snaps the cover onto the rim.", "What does Lio snap the cover onto?", "the rim"),
    WH("Tala unlatched the gate from the post.", "What did Tala unlatch the gate from?", "the post"),
    WH("Tala unlatches the gate from the post.", "What does Tala unlatch the gate from?", "the post"),
    WH("Mira unsnapped the pouch from the belt.", "What did Mira unsnap the pouch from?", "the belt"),
    WH("Mira unsnaps the pouch from the belt.", "What does Mira unsnap the pouch from?", "the belt"),
    WH("Neris scraped the wax from the tray.", "What did Neris scrape the wax from?", "the tray"),
    WH("Neris scrapes the wax from the tray.", "What does Neris scrape the wax from?", "the tray"),
    WH("Arin enclosed the card in the envelope.", "What did Arin enclose the card in?", "the envelope"),
    WH("Arin encloses the card in the envelope.", "What does Arin enclose the card in?", "the envelope"),
};

static const Case evaluation[] = {
    WH("Iona compared the two designs to the reference.", "What did Iona compare the two designs to?", "the reference"),
    WH("Tovin contrasted the draft with the revision.", "What did Tovin contrast with the revision?", "the draft"),
    WH("Kito distinguished the green sample from the blue sample.", "What did Kito distinguish the green sample from?", "the blue sample"),
    WH("Ida differentiates the circles from the ellipses.", "What does Ida differentiate from the ellipses?", "the circles"),
    WH("Rina discriminated the signal from the noise.", "What did Rina discriminate the signal from?", "the noise"),
    WH("Maro related the observation to the hypothesis.", "What did Maro relate to the hypothesis?", "the observation"),
    WH("Olin correlated the readings to the measurements.", "What did Olin correlate the readings to?", "the measurements"),
    WH("Nira equated the mark with the code.", "What did Nira equate the mark with?", "the code"),
    WH("Lora confused the serial number with the batch number.", "What did Lora confuse the serial number with?", "the batch number"),
    WH("Arin mistook the reflection for a doorway.", "What did Arin mistake the reflection for?", "a doorway"),
    WH("Evan prefers paper to plastic.", "What does Evan prefer paper to?", "plastic"),
    WH("Evan preferred paper over plastic.", "What did Evan prefer over plastic?", "paper"),
    WH("Evan preferred paper over plastic.", "Over what did Evan prefer paper?", "plastic"),
    WH("The planners prioritize maintenance over expansion.", "What do the planners prioritize over expansion?", "maintenance"),
    WH("The planners prioritise maintenance over expansion.", "What do the planners prioritise maintenance over?", "expansion"),
    WH("Neris benchmarked the prototype against the baseline.", "What did Neris benchmark the prototype against?", "the baseline"),
    WH("Neris benchmarked the prototype against the baseline.", "Against what did Neris benchmark the prototype?", "the baseline"),
    WH("Doran checked the manifest against the receipt.", "What did Doran check against the receipt?", "the manifest"),
    WH("Senna verified the readings against the standard.", "What did Senna verify the readings against?", "the standard"),
    WH("Rul validated the model against the records.", "What did Rul validate against the records?", "the model"),
    WH("Yuna tested the assembly against the tolerance.", "What did Yuna test the assembly against?", "the tolerance"),
    WH("Durin matched the sample against the control.", "What did Durin match against the control?", "the sample"),
    WH("Iona calibrated the instrument against the reference.", "What did Iona calibrate the instrument against?", "the reference"),
    WH("Kito normalized the values against the baseline.", "What did Kito normalize against the baseline?", "the values"),
    WH("Rina scaled the observations against the reference.", "What did Rina scale the observations against?", "the reference"),
    WH("Garen attributed the discoloration to moisture.", "What did Garen attribute the discoloration to?", "moisture"),
    WH("Mave ascribed the delay to congestion.", "What did Mave ascribe to congestion?", "the delay"),
    WH("Lira traced the error to the connector.", "What did Lira trace the error to?", "the connector"),
    WH("Maro based the estimate on the invoice.", "What did Maro base the estimate on?", "the invoice"),
    WH("Olin grounded the argument in the records.", "What did Olin ground the argument in?", "the records"),
    WH("Ida characterized the shape as a cylinder.", "What did Ida characterize the shape as?", "a cylinder"),
    WH("Ida characterises the sample as a mixture.", "What does Ida characterise the sample as?", "a mixture"),
    WH("Nira cited the passage as evidence.", "What did Nira cite as evidence?", "the passage"),
    WH("The reflection was mistaken for a doorway by Arin.", "What did Arin mistake for a doorway?", "The reflection"),
    WH("The shape was characterized as a cylinder by Ida.", "What did Ida characterize the shape as?", "a cylinder"),
    POLAR("Lora confused the serial number with the batch number.", "Did Lora confuse the serial number with the batch number?", "一致"),
    POLAR("Lora did not confuse the serial number with the batch number.", "Did Lora confuse the serial number with the batch number?", "反証"),
    ABSENT("Lora did not confuse the serial number with the batch number.", "What did Lora confuse the serial number with?"),
    ABSENT("Lora confused the serial number with the batch number. Lora did not confuse the serial number with the batch number.",
           "What did Lora confuse the serial number with?"),
    SOURCE("Lora confused the serial number with the batch number. Lora did not confuse the batch number with the serial number.",
           "What did Lora confuse the serial number with?", "the batch number", "Lora confused the serial number with the batch number."),
    ABSENT("Evan preferred paper to plastic.", "What did Evan prefer plastic to?"),
    ABSENT("Mave ascribed the delay to congestion.", "What did Mave ascribe congestion to?"),
    ABSENT("Mave might ascribe the delay to congestion.", "What did Mave ascribe the delay to?"),
    ABSENT("Mave ascribed the delay to congestion.", "Did congestion cause the delay?"),
    ABSENT("Neris benchmarked the prototype against the baseline.", "Was the prototype better than the baseline?"),
    ABSENT("Iona preferred paper over plastic. Iona preferred paper over canvas.", "What did Iona prefer paper over?"),
    WH("Lio aligned the grid with the edge.", "What did Lio align the grid with?", "the edge"),
    WH("Mira synchronizes the timer with the clock.", "What does Mira synchronize the timer with?", "the clock"),
    WH("Tala synchronised the display with the timer.", "What did Tala synchronise the display with?", "the timer"),
    WH("The image was superimposed on the map by Jora.", "What did Jora superimpose the image on?", "the map"),
    WH("Mira juxtaposed the drawing with the photograph.", "What did Mira juxtapose the drawing with?", "the photograph"),
    WH("Lio likened the shape to a bell.", "What did Lio liken the shape to?", "a bell"),
    WH("Tala conflated the estimate with the invoice.", "What did Tala conflate with the invoice?", "the estimate"),
    WH("Jora categorized the specimen as a mineral.", "What did Jora categorize the specimen as?", "a mineral"),
    WH("Mira categorised the object as a tool.", "What did Mira categorise the object as?", "a tool"),
    WH("Lio assessed the proposal against the rubric.", "What did Lio assess the proposal against?", "the rubric"),
    WH("Tala appraised the design against the criterion.", "What did Tala appraise the design against?", "the criterion"),
    WH("Jora audited the record against the standard.", "What did Jora audit the record against?", "the standard"),
    WH("Mira screened the sample for lead.", "What did Mira screen the sample for?", "lead"),
    ABSENT("Mira screened the sample for lead.", "Did the sample contain lead?"),
    ABSENT("Lio likened the shape to a bell. Lio likened the shape to a cone.", "What did Lio liken the shape to?"),
    WH("Mira reconciled the ledger with the statement.", "What did Mira reconcile the ledger with?", "the statement"),
    WH("Mira reconciles the ledger with the statement.", "What does Mira reconcile the ledger with?", "the statement"),
    WH("Lio mapped the symbol to the category.", "What did Lio map the symbol to?", "the category"),
    WH("Lio maps the symbol to the category.", "What does Lio map the symbol to?", "the category"),
    WH("Tala corroborated the account with the record.", "What did Tala corroborate the account with?", "the record"),
    WH("Tala corroborates the account with the record.", "What does Tala corroborate the account with?", "the record"),
    WH("Jora grouped the samples by color.", "What did Jora group the samples by?", "color"),
    WH("Jora groups the samples by color.", "What does Jora group the samples by?", "color"),
    WH("Neris sorted the cards by size.", "What did Neris sort the cards by?", "size"),
    WH("Neris sorts the cards by size.", "What does Neris sort the cards by?", "size"),
    WH("Iona graded the essay against the rubric.", "What did Iona grade the essay against?", "the rubric"),
    WH("Iona grades the essay against the rubric.", "What does Iona grade the essay against?", "the rubric"),
    ABSENT("Mira did not reconcile the ledger with the statement.", "What did Mira reconcile the ledger with?"),
    ABSENT("Mira might reconcile the ledger with the statement.", "What did Mira reconcile the ledger with?"),
    WH("Mira ranked the entries by score.", "What did Mira rank the entries by?", "score"),
    WH("Mira ranks the entries by score.", "What does Mira rank the entries by?", "score"),
    ABSENT("Mira did not rank the entries by score.", "What did Mira rank the entries by?"),
    ABSENT("Mira ranked the entries by score. Mira did not rank the entries by score.", "What did Mira rank the entries by?"),
    POLAR("Mira did not rank the entries by score.", "Did Mira rank the entries by score?", "反証"),
    ABSENT("Mira might rank the entries by score.", "What did Mira rank the entries by?"),
    WH("Lio rated the proposal against the rubric.", "What did Lio rate the proposal against?", "the rubric"),
    WH("Lio rates the proposal against the rubric.", "What does Lio rate the proposal against?", "the rubric"),
    WH("Tala judged the essay by style.", "What did Tala judge the essay by?", "style"),
    WH("Tala judges the essay by style.", "What does Tala judge the essay by?", "style"),
    WH("Jora tagged the record as a duplicate.", "What did Jora tag the record as?", "a duplicate"),
    WH("Jora tags the record as a duplicate.", "What does Jora tag the record as?", "a duplicate"),
    WH("Neris partitioned the collection into three groups.", "What did Neris partition the collection into?", "three groups"),
    WH("Neris partitions the collection into three groups.", "What does Neris partition the collection into?", "three groups"),
    WH("Iona stratified the samples by age.", "What did Iona stratify the samples by?", "age"),
    WH("Iona stratifies the samples by age.", "What does Iona stratify the samples by?", "age"),
    WH("Mira indexed the entries by date.", "What did Mira index the entries by?", "date"),
    WH("Mira indexes the entries by date.", "What does Mira index the entries by?", "date"),
    WH("Lio subdivided the plot into smaller parcels.", "What did Lio subdivide the plot into?", "smaller parcels"),
    WH("Lio subdivides the plot into smaller parcels.", "What does Lio subdivide the plot into?", "smaller parcels"),
    WH("Mira crosschecked the figures against the ledger.", "What did Mira crosscheck the figures against?", "the ledger"),
    WH("Nora crosschecks the entries against the receipt.", "What does Nora crosscheck against the receipt?", "the entries"),
    WH("Lio tabulated the responses by category.", "What did Lio tabulate the responses by?", "category"),
    WH("Tala tabulates the records by month.", "What does Tala tabulate by month?", "the records"),
    WH("Nora arranged the cards by color.", "What did Nora arrange the cards by?", "color"),
    WH("Jora arranges the pages by date.", "What does Jora arrange by date?", "the pages"),
    WH("Mira ordered the samples by weight.", "What did Mira order the samples by?", "weight"),
    WH("Lio orders the folders by year.", "What does Lio order by year?", "the folders"),
    WH("Tala sorted the beads into two piles.", "What did Tala sort the beads into?", "two piles"),
    WH("Nora sorts the letters into three stacks.", "What does Nora sort into three stacks?", "the letters"),
    WH("Jora grouped the entries into four sets.", "What did Jora group the entries into?", "four sets"),
    WH("Mira groups the cards into two sets.", "What does Mira group into two sets?", "the cards"),
    ABSENT("Mira did not crosscheck the figures against the ledger.", "What did Mira crosscheck the figures against?"),
    ABSENT("Mira might crosscheck the figures against the ledger.", "What did Mira crosscheck the figures against?"),
    ABSENT("Mira crosschecked the figures against the ledger. Mira did not crosscheck the figures against the ledger.", "What did Mira crosscheck the figures against?"),
    POLAR("Mira did not crosscheck the figures against the ledger.", "Did Mira crosscheck the figures against the ledger?", "反証"),
    WH("Nora reclassified the sample as a mineral.", "What did Nora reclassify the sample as?", "a mineral"),
    WH("Nora reclassifies the sample as a mineral.", "What does Nora reclassify the sample as?", "a mineral"),
    ABSENT("Nora did not reclassify the sample as a mineral.", "What did Nora reclassify the sample as?"),
    ABSENT("Nora reclassified the sample as a mineral. Nora did not reclassify the sample as a mineral.", "What did Nora reclassify the sample as?"),
    POLAR("Nora did not reclassify the sample as a mineral.", "Did Nora reclassify the sample as a mineral?", "反証"),
    ABSENT("Nora might reclassify the sample as a mineral.", "What did Nora reclassify the sample as?"),
    WH("Nora reclassified the sample as a mineral.", "What did Nora reclassify as a mineral?", "the sample"),
    WH("Lio recategorized the entry as a donation.", "What did Lio recategorize the entry as?", "a donation"),
    WH("Lio recategorizes the entry as a donation.", "What does Lio recategorize the entry as?", "a donation"),
    WH("Tala clustered the samples by texture.", "What did Tala cluster the samples by?", "texture"),
    WH("Tala clusters the samples by texture.", "What does Tala cluster the samples by?", "texture"),
    WH("Mira segmented the image into regions.", "What did Mira segment the image into?", "regions"),
    WH("Mira segments the image into regions.", "What does Mira segment the image into?", "regions"),
    WH("Neris relabeled the folder as an archive.", "What did Neris relabel the folder as?", "an archive"),
    WH("Neris relabels the folder as an archive.", "What does Neris relabel the folder as?", "an archive"),
    WH("Arin reordered the cards by date.", "What did Arin reorder the cards by?", "date"),
    WH("Arin reorders the cards by date.", "What does Arin reorder the cards by?", "date"),
};

static const Case compliance[] = {
    WH("Maro registered the patent with the agency.", "Who did Maro register the patent with?", "the agency"),
    WH("Ida filed the application with the clerk.", "What did Ida file with the clerk?", "the application"),
    WH("The board licensed the document for publication.", "What did the board license the document for?", "publication"),
    WH("The board authorized the funds for restoration.", "What did the board authorize for restoration?", "the funds"),
    WH("The board authorised the funds for renovation.", "What did the board authorise the funds for?", "renovation"),
    WH("The committee approved the design for construction.", "What did the committee approve the design for?", "construction"),
    WH("The association qualified Neris for the final.", "Who did the association qualify for the final?", "Neris"),
    WH("The assessor certified the device for laboratory use.", "What did the assessor certify the device for?", "laboratory use"),
    WH("The council accredited the workshop for instruction.", "What did the council accredit the workshop for?", "instruction"),
    WH("The firm contracted Arin for maintenance.", "Who did the firm contract for maintenance?", "Arin"),
    WH("The manager recruited Iona for the project.", "What did the manager recruit Iona for?", "the project"),
    WH("The institute trained Lira for fieldwork.", "Who did the institute train for fieldwork?", "Lira"),
    WH("The committee endorsed Rina for the position.", "What did the committee endorse Rina for?", "the position"),
    WH("The institute enrolled Garen in the course.", "What did the institute enroll Garen in?", "the course"),
    WH("The institute enrols Senna in the programme.", "What does the institute enrol Senna in?", "the programme"),
    WH("The academy admitted Tovin to the programme.", "Who did the academy admit to the programme?", "Tovin"),
    WH("The school banned Doran from the laboratory.", "What did the school ban Doran from?", "the laboratory"),
    WH("The stewards barred Kito from the contest.", "What did the stewards bar Kito from?", "the contest"),
    WH("The group excluded Arin from the panel.", "Who did the group exclude from the panel?", "Arin"),
    WH("The jury disqualified Rina from the contest.", "What did the jury disqualify Rina from?", "the contest"),
    WH("The board exempted Iona from the fee.", "What did the board exempt Iona from?", "the fee"),
    WH("The association expelled Tovin from the league.", "Who did the association expel from the league?", "Tovin"),
    WH("The firm dismissed Garen for misconduct.", "What did the firm dismiss Garen for?", "misconduct"),
    WH("The supervisor disciplined Neris for tardiness.", "What did the supervisor discipline Neris for?", "tardiness"),
    WH("The director reprimanded Yuna for carelessness.", "Who did the director reprimand for carelessness?", "Yuna"),
    WH("The authority fined Rul for obstruction.", "What did the authority fine Rul for?", "obstruction"),
    WH("The association sanctioned Durin for misconduct.", "Who did the association sanction for misconduct?", "Durin"),
    WH("The investigator accused Mave of negligence.", "What did the investigator accuse Mave of?", "negligence"),
    WH("The investigator accused Mave of negligence.", "Of what did the investigator accuse Mave?", "negligence"),
    WH("The board removed Iona as secretary.", "What did the board remove Iona as?", "secretary"),
    WH("The firm dismissed Maro as treasurer.", "What did the firm dismiss Maro as?", "treasurer"),
    WH("The committee absolved Rina of blame.", "What did the committee absolve Rina of?", "blame"),
    WH("Neris was qualified for the final by the association.", "What did the association qualify Neris for?", "the final"),
    POLAR("The board exempted Iona from the fee.", "Did the board exempt Iona from the fee?", "一致"),
    POLAR("The board did not exempt Iona from the fee.", "Did the board exempt Iona from the fee?", "反証"),
    ABSENT("The board did not exempt Iona from the fee.", "What did the board exempt Iona from?"),
    ABSENT("The board might exempt Iona from the fee.", "What did the board exempt Iona from?"),
    ABSENT("The committee approved the design for construction.", "Did the builders construct the design?"),
    ABSENT("The group excluded Arin from the panel.", "What did the group exclude the panel from?"),
    ABSENT("The board exempted Iona from the fee. The board did not exempt Iona from the fee.", "Did the board exempt Iona from the fee?"),
    ABSENT("The board exempted Iona from the fee. The board did not exempt Iona from the fee.", "What did the board exempt Iona from?"),
    SOURCE("The board exempted Iona from the fee. The board did not exempt Senna from the fee.",
           "What did the board exempt Iona from?", "the fee", "The board exempted Iona from the fee."),
    ABSENT("The board exempted Iona from the fee. The board exempted Iona from the survey.", "What did the board exempt Iona from?"),
    WH("The guild inducted Mira into the council.", "What did the guild induct Mira into?", "the council"),
    WH("The board commissioned Lio as a curator.", "Who did the board commission as a curator?", "Lio"),
    WH("The assembly inaugurated Tala as chair.", "What did the assembly inaugurate Tala as?", "chair"),
    WH("The firm seconded Jora to the branch.", "What did the firm second Jora to?", "the branch"),
    WH("The group enlisted Mira for the survey.", "What did the group enlist Mira for?", "the survey"),
    WH("The residents petitioned the council for a crossing.", "What did the residents petition the council for?", "a crossing"),
    WH("The office notified Lio of the delay.", "What did the office notify Lio of?", "the delay"),
    WH("The firm reimbursed Tala for travel.", "What did the firm reimburse Tala for?", "travel"),
    WH("The board compensates Jora for overtime.", "What does the board compensate Jora for?", "overtime"),
    ABSENT("The residents petitioned the council for a crossing.", "Did the council build a crossing?"),
    ABSENT("The firm did not reimburse Tala for travel.", "What did the firm reimburse Tala for?"),
    WH("The clerk reminded Mira of the appointment.", "What did The clerk remind Mira of?", "the appointment"),
    WH("The clerk reminds Mira of the appointment.", "What does The clerk remind Mira of?", "the appointment"),
    ABSENT("The clerk did not remind Mira of the appointment.", "What did The clerk remind Mira of?"),
    ABSENT("The clerk reminded Mira of the appointment. The clerk did not remind Mira of the appointment.", "What did The clerk remind Mira of?"),
    POLAR("The clerk did not remind Mira of the appointment.", "Did The clerk remind Mira of the appointment?", "反証"),
    ABSENT("The clerk might remind Mira of the appointment.", "What did The clerk remind Mira of?"),
    WH("The director briefed Lio on the schedule.", "What did The director brief Lio on?", "the schedule"),
    WH("The director briefs Lio on the schedule.", "What does The director brief Lio on?", "the schedule"),
    WH("The office apprised Tala of the delay.", "What did The office apprise Tala of?", "the delay"),
    WH("The office apprises Tala of the delay.", "What does The office apprise Tala of?", "the delay"),
    WH("The guide acquainted Jora with the procedure.", "What did The guide acquaint Jora with?", "the procedure"),
    WH("The guide acquaints Jora with the procedure.", "What does The guide acquaint Jora with?", "the procedure"),
    WH("The board demoted Neris to a junior role.", "What did The board demote Neris to?", "a junior role"),
    WH("The board demotes Neris to a junior role.", "What does The board demote Neris to?", "a junior role"),
    WH("The council summoned Iona to the hearing.", "What did The council summon Iona to?", "the hearing"),
    WH("The council summons Iona to the hearing.", "What does The council summon Iona to?", "the hearing"),
    WH("The office dispatched Mira to the branch.", "Where did The office dispatch Mira to?", "the branch"),
    WH("The office dispatches Mira to the branch.", "Where does The office dispatch Mira to?", "the branch"),
    WH("The team evacuated Lio from the building.", "Where did The team evacuate Lio from?", "the building"),
    WH("The team evacuates Lio from the building.", "Where does The team evacuate Lio from?", "the building"),
    WH("Nora alerted Lio to the delay.", "What did Nora alert Lio to?", "the delay"),
    WH("Mira alerts Tala to the change.", "What does Mira alert Tala to?", "the change"),
    WH("Jora educated Nora about geometry.", "What did Jora educate Nora about?", "geometry"),
    WH("Lio educates Tala about grammar.", "Who does Lio educate about grammar?", "Tala"),
    WH("Mira coached Nora in singing.", "What did Mira coach Nora in?", "singing"),
    WH("Tala coaches Lio in drawing.", "Who does Tala coach in drawing?", "Lio"),
    WH("Nora debriefed Jora on the visit.", "What did Nora debrief Jora on?", "the visit"),
    WH("Mira debriefs Lio on the meeting.", "What does Mira debrief Lio on?", "the meeting"),
    WH("Tala tutored Mira in algebra.", "What did Tala tutor Mira in?", "algebra"),
    WH("Jora tutors Nora in music.", "Who does Jora tutor in music?", "Nora"),
    WH("The board suspended Mira for lateness.", "What did The board suspend Mira for?", "lateness"),
    WH("The club suspends Lio for misconduct.", "Who does The club suspend for misconduct?", "Lio"),
    WH("The council censured Nora for misconduct.", "What did The council censure Nora for?", "misconduct"),
    WH("The committee censures Tala for lateness.", "Who does The committee censure for lateness?", "Tala"),
    WH("The mayor pardoned Jora for the offense.", "What did The mayor pardon Jora for?", "the offense"),
    WH("The governor pardons Mira for the violation.", "Who does The governor pardon for the violation?", "Mira"),
    WH("The court released Lio from custody.", "What did The court release Lio from?", "custody"),
    WH("The court releases Nora from detention.", "Who does The court release from detention?", "Nora"),
    WH("The board reinstated Tala as chair.", "What did The board reinstate Tala as?", "chair"),
    WH("The club reinstates Jora as secretary.", "Who does The club reinstate as secretary?", "Jora"),
    WH("The clinic cleared Mira for training.", "What did The clinic clear Mira for?", "training"),
    WH("The clinic clears Lio for exercise.", "Who does The clinic clear for exercise?", "Lio"),
    WH("The firm retained Nora as adviser.", "What did The firm retain Nora as?", "adviser"),
    WH("The firm retains Tala as counsel.", "Who does The firm retain as counsel?", "Tala"),
    ABSENT("Nora did not alert Lio to the delay.", "What did Nora alert Lio to?"),
    ABSENT("Nora alerted Lio to the delay. Nora did not alert Lio to the delay.", "What did Nora alert Lio to?"),
    ABSENT("Nora might alert Lio to the delay.", "What did Nora alert Lio to?"),
    POLAR("Nora did not alert Lio to the delay.", "Did Nora alert Lio to the delay?", "反証"),
    ABSENT("The clinic cleared Mira for training.", "Did Mira train?"),
    ABSENT("The board did not reinstate Tala as chair.", "What did The board reinstate Tala as?"),
    WH("Nora instructed Lio in weaving.", "What did Nora instruct Lio in?", "weaving"),
    WH("Nora instructs Lio in weaving.", "What does Nora instruct Lio in?", "weaving"),
    ABSENT("Nora did not instruct Lio in weaving.", "What did Nora instruct Lio in?"),
    ABSENT("Nora instructed Lio in weaving. Nora did not instruct Lio in weaving.", "What did Nora instruct Lio in?"),
    POLAR("Nora did not instruct Lio in weaving.", "Did Nora instruct Lio in weaving?", "反証"),
    ABSENT("Nora might instruct Lio in weaving.", "What did Nora instruct Lio in?"),
    WH("Nora instructed Lio in weaving.", "Who did Nora instruct in weaving?", "Lio"),
    WH("Lio lectured Tala on poetry.", "What did Lio lecture Tala on?", "poetry"),
    WH("Lio lectures Tala on poetry.", "What does Lio lecture Tala on?", "poetry"),
    WH("Tala mentored Mira in drawing.", "What did Tala mentor Mira in?", "drawing"),
    WH("Tala mentors Mira in drawing.", "What does Tala mentor Mira in?", "drawing"),
    WH("Mira oriented Neris to the layout.", "What did Mira orient Neris to?", "the layout"),
    WH("Mira orients Neris to the layout.", "What does Mira orient Neris to?", "the layout"),
    WH("Neris counseled Arin on the budget.", "What did Neris counsel Arin on?", "the budget"),
    WH("Neris counsels Arin on the budget.", "What does Neris counsel Arin on?", "the budget"),
    WH("Arin quizzed Nora on history.", "What did Arin quiz Nora on?", "history"),
    WH("Arin quizzes Nora on history.", "What does Arin quiz Nora on?", "history"),
    WH("Nora convicted Lio of fraud.", "What did Nora convict Lio of?", "fraud"),
    WH("Nora convicts Lio of fraud.", "What does Nora convict Lio of?", "fraud"),
    ABSENT("Nora did not convict Lio of fraud.", "What did Nora convict Lio of?"),
    ABSENT("Nora convicted Lio of fraud. Nora did not convict Lio of fraud.", "What did Nora convict Lio of?"),
    POLAR("Nora did not convict Lio of fraud.", "Did Nora convict Lio of fraud?", "反証"),
    ABSENT("Nora might convict Lio of fraud.", "What did Nora convict Lio of?"),
    WH("Nora convicted Lio of fraud.", "Who did Nora convict of fraud?", "Lio"),
    WH("Lio acquitted Tala of the charge.", "What did Lio acquit Tala of?", "the charge"),
    WH("Lio acquits Tala of the charge.", "What does Lio acquit Tala of?", "the charge"),
    WH("Tala evicted Mira from the property.", "What did Tala evict Mira from?", "the property"),
    WH("Tala evicts Mira from the property.", "What does Tala evict Mira from?", "the property"),
    WH("Mira ousted Neris from the committee.", "What did Mira oust Neris from?", "the committee"),
    WH("Mira ousts Neris from the committee.", "What does Mira oust Neris from?", "the committee"),
    WH("Neris disbarred Arin from legal practice.", "What did Neris disbar Arin from?", "legal practice"),
    WH("Neris disbars Arin from legal practice.", "What does Neris disbar Arin from?", "legal practice"),
    WH("Arin reappointed Nora as treasurer.", "What did Arin reappoint Nora as?", "treasurer"),
    WH("Arin reappoints Nora as treasurer.", "What does Arin reappoint Nora as?", "treasurer"),
};

static const Case journey[] = {
    WH("Neris hiked from Alder to Brook.", "Where did Neris hike from Alder to?", "Brook"),
    WH("Neris hiked from Alder to Brook.", "Where did Neris hike to Brook from?", "Alder"),
    WH("Neris hiked to Brook from Alder.", "Where did Neris hike from Alder to?", "Brook"),
    WH("Neris hiked from Alder to Brook.", "Who hiked from Alder to Brook?", "Neris"),
    WH("Olin cycled from Holt to Vale.", "Where did Olin cycle from?", "Holt"),
    WH("Yuna journeyed from Ridge to Marsh.", "Where did Yuna journey from Ridge to?", "Marsh"),
    WH("Evan trekked from Cedar to Oak.", "Where did Evan trek from?", "Cedar"),
    WH("Iona strolls from Shore to Hill.", "Where does Iona stroll from Shore to?", "Hill"),
    WH("Rul sprinted from Lane to Gate.", "Where did Rul sprint from Lane to?", "Gate"),
    WH("Maro wandered from Crest to Lake.", "Where did Maro wander from?", "Crest"),
    WH("The climbers climb from the valley to the summit.", "Where do the climbers climb from?", "the valley"),
    WH("Tovin descended from the ridge to the plain.", "Where did Tovin descend from the ridge to?", "the plain"),
    WH("The balloon drifted from the field to the river.", "Where did the balloon drift from?", "the field"),
    WH("Mave rowed from the pier to the island.", "Where did Mave row from the pier to?", "the island"),
    WH("Rina kayaked from Cove to Bay.", "Where did Rina kayak from?", "Cove"),
    WH("Garen skied from Summit to Chalet.", "Where did Garen ski from Summit to?", "Chalet"),
    WH("The bird glided from the tree to the roof.", "Where did the bird glide from?", "the tree"),
    WH("The beetle crawled from the hedge to the bank.", "Where did the beetle crawl from the hedge to?", "the bank"),
    WH("Senna escaped from the shed to the yard.", "Where did Senna escape from?", "the shed"),
    WH("Arin retreated from the bluff to the valley.", "Where did Arin retreat from the bluff to?", "the valley"),
    WH("The team advanced from the camp to the ridge.", "Where did the team advance from?", "the camp"),
    WH("The rabbit emerged from the tunnel into the field.", "Where did the rabbit emerge from the tunnel into?", "the field"),
    WH("The liquid spilled from the jar into the basin.", "Where did the liquid spill from?", "the jar"),
    WH("The liquid spilled from the jar into the basin.", "Into where did the liquid spill from the jar?", "the basin"),
    WH("The liquid spilt from the jar into the basin.", "Where did the liquid spill from the jar into?", "the basin"),
    WH("Water leaked from the tank into the trench.", "Where did water leak from?", "the tank"),
    WH("Nira arrived at Brook from Alder.", "Where did Nira arrive from Alder at?", "Brook"),
    WH("Lora arrived in Alder from Brook.", "Where did Lora arrive from Brook in?", "Alder"),
    WH("Tomas departed from Cedar for Marsh.", "Where did Tomas depart from Cedar for?", "Marsh"),
    WH("Ida left from the pier for the island.", "Where did Ida leave from?", "the pier"),
    WH("Rina set off from the camp for the ridge.", "Where did Rina set off from the camp for?", "the ridge"),
    WH("Neris headed from the station for the theater.", "Where did Neris head from?", "the station"),
    POLAR("Neris hiked from Alder to Brook.", "Did Neris hike from Alder to Brook?", "一致"),
    POLAR("Neris did not hike from Alder to Brook.", "Did Neris hike from Alder to Brook?", "反証"),
    ABSENT("Neris did not hike from Alder to Brook.", "Where did Neris hike from Alder to?"),
    ABSENT("Neris hiked from Alder to Brook.", "Where did Neris hike from Brook to?"),
    ABSENT("Neris hiked from Alder to Brook.", "Where does Neris hike from Alder to?"),
    ABSENT("Neris hiked from Alder to Brook. Neris hiked from Alder to Crest.", "Where did Neris hike from Alder to?"),
    ABSENT("Neris hiked from Alder to Brook. Neris did not hike from Alder to Brook.", "Did Neris hike from Alder to Brook?"),
    ABSENT("Neris hiked from Alder to Brook. Neris did not hike from Alder to Brook.", "Where did Neris hike from Alder to?"),
    SOURCE("Neris hiked from Alder to Brook. Neris did not hike from Brook to Alder.",
           "Where did Neris hike from Alder to?", "Brook", "Neris hiked from Alder to Brook."),
    WH("The travelers hike from Brook to Alder.", "Where do the travelers hike from Brook to?", "Alder"),
    WH("The travelers hike from Brook to Alder.", "From where do the travelers hike to Alder?", "Brook"),
    ABSENT("Neris might hike from Alder to Brook.", "Where did Neris hike from Alder to?"),
    ABSENT("Neris hiked from Alder.", "Where did Neris hike from Alder to?"),
    ABSENT("Neris hiked from Alder to dawn.", "Where did Neris hike from Alder to?"),
    ABSENT("The liquid spilled from the jar into the basin.", "When did the liquid spill from the jar?"),
    ABSENT("Tomas departed from Cedar for Marsh.", "Did Tomas arrive at Marsh?"),
    WH("Mira paddled from Cove to Inlet.", "Where did Mira paddle from Cove to?", "Inlet"),
    WH("The vessel cruised from Bay to Port.", "Where did the vessel cruise from?", "Bay"),
    WH("The leaf floated from Pool to Brook.", "Where did the leaf float from Pool to?", "Brook"),
    WH("Lio waded from the bank to the island.", "Where did Lio wade from?", "the bank"),
    WH("Tala jogs from Lane to Park.", "Where does Tala jog from Lane to?", "Park"),
    WH("Jora limped from Gate to Hall.", "Where did Jora limp from?", "Gate"),
    WH("The rabbit hopped from the field to the hedge.", "Where did the rabbit hop from the field to?", "the hedge"),
    WH("Mira leaped from Rock to Shore.", "Where did Mira leap from?", "Rock"),
    WH("Lio leapt from the ledge to the deck.", "Where did Lio leap from the ledge to?", "the deck"),
    WH("Tala skated from the bridge to the rink.", "Where did Tala skate from?", "the bridge"),
    WH("Jora dashed from the hall to the yard.", "Where did Jora dash from the hall to?", "the yard"),
    WH("Mira raced from Hill to Vale.", "Who raced from Hill to Vale?", "Mira"),
    WH("Lio rambled from Grove to Lake.", "Where did Lio ramble from?", "Grove"),
    WH("Tala roamed from Ridge to Marsh.", "Where did Tala roam from Ridge to?", "Marsh"),
    WH("The stream meandered from the hills to the lake.", "Where did the stream meander from?", "the hills"),
    WH("The team withdrew from Camp to Base.", "Where did the team withdraw from Camp to?", "Base"),
    ABSENT("Mira might paddle from Cove to Inlet.", "Where did Mira paddle from Cove to?"),
    ABSENT("Mira paddled from Cove to Inlet. Mira paddled from Cove to Bay.", "Where did Mira paddle from Cove to?"),
    WH("Mira trudged from Camp to Gate.", "Where did Mira trudge from Camp to?", "Gate"),
    WH("Mira trudges from Camp to Gate.", "Where does Mira trudge from?", "Camp"),
    ABSENT("Mira did not trudge from Camp to Gate.", "Where did Mira trudge from Camp to?"),
    ABSENT("Mira trudged from Camp to Gate. Mira did not trudge from Camp to Gate.", "Where did Mira trudge from Camp to?"),
    POLAR("Mira did not trudge from Camp to Gate.", "Did Mira trudge from Camp to Gate?", "反証"),
    ABSENT("Mira might trudge from Camp to Gate.", "Where did Mira trudge from Camp to?"),
    WH("Lio sauntered from Lane to Park.", "Where did Lio saunter from Lane to?", "Park"),
    WH("Lio saunters from Lane to Park.", "Where does Lio saunter from?", "Lane"),
    WH("Tala shuffled from Hall to Yard.", "Where did Tala shuffle from Hall to?", "Yard"),
    WH("Tala shuffles from Hall to Yard.", "Where does Tala shuffle from?", "Hall"),
    WH("The horse trotted from Field to Stable.", "Where did The horse trot from Field to?", "Stable"),
    WH("The horse trots from Field to Stable.", "Where does The horse trot from?", "Field"),
    WH("The horse galloped from Ridge to Vale.", "Where did The horse gallop from Ridge to?", "Vale"),
    WH("The horse gallops from Ridge to Vale.", "Where does The horse gallop from?", "Ridge"),
    WH("The horse cantered from Meadow to Track.", "Where did The horse canter from Meadow to?", "Track"),
    WH("The horse canters from Meadow to Track.", "Where does The horse canter from?", "Meadow"),
    WH("The water seeped from the tank to the trench.", "Where did The water seep from the tank to?", "the trench"),
    WH("The water seeps from the tank to the trench.", "Where does The water seep from?", "the tank"),
    WH("The water trickled from the gutter to the basin.", "Where did The water trickle from the gutter to?", "the basin"),
    WH("The water trickles from the gutter to the basin.", "Where does The water trickle from?", "the gutter"),
    WH("The sled slid from Hill to Vale.", "Where did The sled slide from Hill to?", "Vale"),
    WH("The tray slides from Shelf to Bench.", "Where does The tray slide from?", "Shelf"),
    WH("The ball tumbled from Ridge to Field.", "Where did The ball tumble from Ridge to?", "Field"),
    WH("The stone tumbles from Bank to Brook.", "Where does The stone tumble from?", "Bank"),
    WH("The wheel rolled from Lane to Gate.", "Where did The wheel roll from Lane to?", "Gate"),
    WH("The ball rolls from Court to Yard.", "Where does The ball roll from?", "Court"),
    WH("The mouse scurried from Wall to Desk.", "Where did The mouse scurry from Wall to?", "Desk"),
    WH("The mouse scurries from Door to Shelf.", "Where does The mouse scurry from?", "Door"),
    WH("The puppy scampered from Porch to Yard.", "Where did The puppy scamper from Porch to?", "Yard"),
    WH("The kitten scampers from Chair to Mat.", "Where does The kitten scamper from?", "Chair"),
    WH("Mira staggered from Hall to Gate.", "Where did Mira stagger from Hall to?", "Gate"),
    WH("Tala staggers from Room to Porch.", "Where does Tala stagger from?", "Room"),
    WH("Nora strode from Camp to Bridge.", "Where did Nora stride from Camp to?", "Bridge"),
    WH("Lio strides from Park to Lane.", "Where does Lio stride from?", "Park"),
    ABSENT("Nora did not stride from Camp to Bridge.", "Where did Nora stride from Camp to?"),
    ABSENT("Nora strode from Camp to Bridge. Nora did not stride from Camp to Bridge.", "Where did Nora stride from Camp to?"),
    ABSENT("Nora might stride from Camp to Bridge.", "Where did Nora stride from Camp to?"),
    POLAR("Nora did not stride from Camp to Bridge.", "Did Nora stride from Camp to Bridge?", "反証"),
    WH("Nora plodded from Alder to Brook.", "Where did Nora plod from Alder to?", "Brook"),
    WH("Nora plods from Alder to Brook.", "Where does Nora plod from?", "Alder"),
    ABSENT("Nora did not plod from Alder to Brook.", "Where did Nora plod from Alder to?"),
    ABSENT("Nora plodded from Alder to Brook. Nora did not plod from Alder to Brook.", "Where did Nora plod from Alder to?"),
    POLAR("Nora did not plod from Alder to Brook.", "Did Nora plod from Alder to Brook?", "反証"),
    ABSENT("Nora might plod from Alder to Brook.", "Where did Nora plod from Alder to?"),
    WH("Nora plodded from Alder to Brook.", "Who plodded from Alder to Brook?", "Nora"),
    WH("Lio bounced from Gate to Hall.", "Where did Lio bounce from Gate to?", "Hall"),
    WH("Lio bounces from Gate to Hall.", "Where does Lio bounce from?", "Gate"),
    WH("Tala hobbled from Cove to Hill.", "Where did Tala hobble from Cove to?", "Hill"),
    WH("Tala hobbles from Cove to Hill.", "Where does Tala hobble from?", "Cove"),
    WH("Mira crept from Lane to Park.", "Where did Mira creep from Lane to?", "Park"),
    WH("Mira creeps from Lane to Park.", "Where does Mira creep from?", "Lane"),
    WH("Neris swooped from Roof to Garden.", "Where did Neris swoop from Roof to?", "Garden"),
    WH("Neris swoops from Roof to Garden.", "Where does Neris swoop from?", "Roof"),
    WH("Arin darted from Bridge to Camp.", "Where did Arin dart from Bridge to?", "Camp"),
    WH("Arin darts from Bridge to Camp.", "Where does Arin dart from?", "Bridge"),
};

static size_t run_cases(const Knowledge *k, const Case *cases, size_t n, const char *name)
{
    size_t pass = 0;
    for (size_t i = 0; i < n; ++i) {
        const Case *t = cases + i;
        HmGraph source = {.body = t->body};
        Evidence e = {0};
        bool polar = false;
        const bool ok = hm_valency_project(k, &source, t->question, &e, &polar);
        bool same = ok && (t->answer ?
            e.n == 1 && t->polar == polar &&
            !strcmp(e.e[0].value, t->answer) &&
            !strcmp(e.e[0].document, t->proof) &&
            !strcmp(e.e[0].version, "hds-valency-catalog-v1") :
            e.n == 0);
        if (!same) fprintf(stderr, "%s %zu: %s | %s -> %s (expected %s; proof %s)\n",
                           name, i, t->body, t->question,
                           e.n ? e.e[0].value : "(none)", t->answer ? t->answer : "(none)",
                           e.n ? e.e[0].document : "(none)");
        pass += same;
        evidence_free(&e);
    }
    printf("%s: %zu/%zu\n", name, pass, n);
    return pass;
}

typedef struct {
    const char *body, *original, *adopted, *follow, *answer;
} Follow;

static const Follow followups[] = {
    {"Iona attached the panel to the shelf.", "What did Iona attach to the shelf?",
     "the panel", "To what?", "the shelf"},
    {"Neris hiked from Alder to Brook.", "Where did Neris hike from?",
     "Alder", "To where?", "Brook"},
    {"Neris hiked from Alder to Brook.", "Where did Neris hike from?",
     "Alder", "Who?", "Neris"},
    {"The board exempted Iona from the fee.", "Who did the board exempt from the fee?",
     "Iona", "From what?", "the fee"},
    {"Iona attached the panel to the shelf.", "What did Iona attach to the shelf?",
     "the door", "To what?", NULL},
    {"Neris hiked from Alder to Brook.", "Where did Neris hike from?",
     "Alder", "When?", NULL},
};

static size_t run_followups(const Knowledge *k)
{
    size_t pass = 0;
    for (size_t i = 0; i < sizeof followups / sizeof *followups; ++i) {
        const Follow *t = followups + i;
        HmGraph graph = {.body = t->body};
        Evidence e = {0};
        const bool ok = hm_valency_followup(k, &graph, t->original, t->adopted, t->body, t->follow, &e);
        const bool same = ok && (t->answer ?
            e.n == 1 && !strcmp(e.e[0].value, t->answer) && !strcmp(e.e[0].document, t->body) &&
            !strcmp(e.e[0].version, "hds-valency-context-v1") : e.n == 0);
        if (!same) fprintf(stderr, "follow %zu: %s -> %s (expected %s)\n", i, t->follow,
                           e.n ? e.e[0].value : "(none)", t->answer ? t->answer : "(none)");
        pass += same;
        evidence_free(&e);
    }
    printf("followups: %zu/%zu\n", pass, sizeof followups / sizeof *followups);
    return pass;
}

typedef struct {const char *body,*question,*old,*answer;} Correction;
static const Correction corrections[] = {
    {"The investigator accused Mave of negligence.", "Of what did the investigator accuse Mave?", "Mave of negligence", "negligence"},
    {"The liquid spilled from the jar into the basin.", "Where did the liquid spill from?", "from the jar into the basin", "the jar"},
    {"The liquid spilled from the jar into the basin.", "Into where did the liquid spill from the jar?", "from the jar into the basin", "the basin"},
    {"The investigator accused Mave of negligence.", "Of what did the investigator accuse Mave?", "negligence", NULL},
    {"The liquid spilled from the jar into the basin.", "Where did the liquid spill from?", "from the jar", NULL},
    {"The liquid spilled from the jar into the basin.", "Where did the liquid spill from?", "from the barrel into the basin", NULL},
    {"The liquid spilled from the jar into the basin.", "Where did the oil spill from?", "from the jar into the basin", NULL},
    {"The liquid spilled from the jar into the basin. The liquid did not spill from the jar into the basin.",
     "Where did the liquid spill from?", "from the jar into the basin", NULL},
    {"The liquid spilled from the jar into the basin. The liquid spilled from the bottle into the basin.",
     "Where did the liquid spill from?", "from the jar into the basin", NULL},
    {"The investigator might accuse Mave of negligence.", "Of what did the investigator accuse Mave?", "Mave of negligence", NULL},
    {"The investigator accused Mave of negligence.", "What did the investigator accuse?", "Mave of negligence", NULL},
    {"The office notified Lio of the delay.", "What did the office notify Lio of?", "Lio of the delay", "the delay"},
    {"The firm reimbursed Tala for travel.", "What did the firm reimburse Tala for?", "Tala for travel", "travel"},
    {"The office notified Lio of the delay.", "What did the office notify Lio of?", "Lio of the change", NULL},
};
static size_t run_corrections(const Knowledge *k)
{
    size_t pass = 0;
    for(size_t i=0;i<sizeof corrections/sizeof *corrections;i++){
        const Correction *t=corrections+i;
        Evidence e={0};
        const bool ok=hm_valency_growth_correction(k,t->body,t->question,t->old,&e);
        const bool same=ok&&(t->answer?
            e.n==1&&!strcmp(e.e[0].value,t->answer)&&!strcmp(e.e[0].document,t->body):!e.n);
        if(!same)fprintf(stderr,"correction %zu: %s | %s -> %s (expected %s)\n",i,t->question,t->old,
                        e.n?e.e[0].value:"(none)",t->answer?t->answer:"(none)");
        pass+=same;evidence_free(&e);
    }
    printf("role corrections: %zu/%zu\n",pass,sizeof corrections/sizeof *corrections);
    return pass;
}
typedef struct {
    Case source;
    const char *role_marker;
    bool conflict;
} ChatCase;

static const ChatCase chats[] = {
    {WH("Iona attached the panel to the shelf.", "What did Iona attach the panel to?", "the shelf"), "to", false},
    {WH("Neris routed the cable through the conduit.", "What did Neris route the cable through?", "the conduit"), "through", false},
    {WH("The panel was attached to the shelf by Iona.", "What did Iona attach the panel to?", "the shelf"), "to", false},
    {WH("Neris benchmarked the prototype against the baseline.", "What did Neris benchmark the prototype against?", "the baseline"), "against", false},
    {WH("Garen attributed the discoloration to moisture.", "What did Garen attribute the discoloration to?", "moisture"), "to", false},
    {WH("Arin mistook the reflection for a doorway.", "What did Arin mistake the reflection for?", "a doorway"), "for", false},
    {WH("The manager recruited Iona for the project.", "What did the manager recruit Iona for?", "the project"), "for", false},
    {WH("The academy admitted Tovin to the programme.", "Who did the academy admit to the programme?", "Tovin"), NULL, false},
    {WH("The board exempted Iona from the fee.", "What did the board exempt Iona from?", "the fee"), "from", false},
    {WH("Neris hiked from Alder to Brook.", "Where did Neris hike from Alder to?", "Brook"), "to", false},
    {WH("Garen skied from Summit to Chalet.", "Where did Garen ski from Summit to?", "Chalet"), "to", false},
    {WH("The investigator accused Mave of negligence.", "Of what did the investigator accuse Mave?", "negligence"), "of", false},
    {WH("The liquid spilled from the jar into the basin.", "Where did the liquid spill from?", "the jar"), "from", false},
    {POLAR("Rina did not glue the tile to the board.", "Did Rina glue the tile to the board?", "反証"), NULL, false},
    {ABSENT("Rina did not glue the tile to the board.", "What did Rina glue the tile to?"), NULL, false},
    {ABSENT("Rina glued the tile to the board. Rina did not glue the tile to the board.", "What did Rina glue the tile to?"), NULL, true},
    {ABSENT("Rina glued the tile to the board. Rina didn't glue the tile to the board.", "What did Rina glue the tile to?"), NULL, true},
    {ABSENT("Rina glued the tile to the board. Rina didn’t glue the tile to the board.", "What did Rina glue the tile to?"), NULL, true},
    {ABSENT("Lora confused the serial number with the batch number. Lora did not confuse the serial number with the batch number.", "What did Lora confuse the serial number with?"), NULL, true},
    {ABSENT("The board exempted Iona from the fee. The board did not exempt Iona from the fee.", "What did the board exempt Iona from?"), NULL, true},
    {ABSENT("Neris hiked from Alder to Brook. Neris did not hike from Alder to Brook.", "Where did Neris hike from Alder to?"), NULL, true},
    {WH("Mira affixed the label to the crate.", "What did Mira affix the label to?", "the crate"), "to", false},
    {WH("Lio likened the shape to a bell.", "What did Lio liken the shape to?", "a bell"), "to", false},
    {WH("The office notified Lio of the delay.", "What did the office notify Lio of?", "the delay"), "of", false},
    {WH("Mira paddled from Cove to Inlet.", "Where did Mira paddle from Cove to?", "Inlet"), "to", false},
    {WH("Mira crimped the terminal to the wire.", "What did Mira crimp the terminal to?", "the wire"), "to", false},
    {WH("Lio stapled the notice to the board.", "What did Lio staple the notice to?", "the board"), "to", false},
    {WH("Mira reconciled the ledger with the statement.", "What did Mira reconcile the ledger with?", "the statement"), "with", false},
    {WH("Iona graded the essay against the rubric.", "What did Iona grade the essay against?", "the rubric"), "against", false},
    {WH("The firm reimbursed Tala for travel.", "What did the firm reimburse Tala for?", "travel"), "for", false},
    {ABSENT("The office notified Lio of the delay. The office did not notify Lio of the delay.", "What did the office notify Lio of?"), NULL, true},
    {WH("Mira spliced the wire to the cable.", "What did Mira splice the wire to?", "the cable"), "to", false},
    {ABSENT("Mira spliced the wire to the cable. Mira did not splice the wire to the cable.", "What did Mira splice the wire to?"), NULL, true},
    {WH("Lio sutured the fabric to the lining.", "What did Lio suture the fabric to?", "the lining"), "to", false},
    {WH("Mira ranked the entries by score.", "What did Mira rank the entries by?", "score"), "by", false},
    {ABSENT("Mira ranked the entries by score. Mira did not rank the entries by score.", "What did Mira rank the entries by?"), NULL, true},
    {WH("Lio rated the proposal against the rubric.", "What did Lio rate the proposal against?", "the rubric"), "against", false},
    {WH("The clerk reminded Mira of the appointment.", "What did The clerk remind Mira of?", "the appointment"), "of", false},
    {ABSENT("The clerk reminded Mira of the appointment. The clerk did not remind Mira of the appointment.", "What did The clerk remind Mira of?"), NULL, true},
    {WH("The director briefed Lio on the schedule.", "What did The director brief Lio on?", "the schedule"), "on", false},
    {WH("Mira trudged from Camp to Gate.", "Where did Mira trudge from Camp to?", "Gate"), "to", false},
    {ABSENT("Mira trudged from Camp to Gate. Mira did not trudge from Camp to Gate.", "Where did Mira trudge from Camp to?"), NULL, true},
    {WH("Lio sauntered from Lane to Park.", "Where did Lio saunter from?", "Lane"), "from", false},
    {WH("Nora peeled the label from the jar.", "What did Nora peel the label from?", "the jar"), "from", false},
    {ABSENT("Nora peeled the label from the jar. Nora did not peel the label from the jar.", "What did Nora peel the label from?"), NULL, true},
    {WH("Mira crosschecked the figures against the ledger.", "What did Mira crosscheck the figures against?", "the ledger"), "against", false},
    {WH("Nora alerted Lio to the delay.", "What did Nora alert Lio to?", "the delay"), "to", false},
    {ABSENT("Nora alerted Lio to the delay. Nora did not alert Lio to the delay.", "What did Nora alert Lio to?"), NULL, true},
    {WH("The board reinstated Tala as chair.", "What did The board reinstate Tala as?", "chair"), "as", false},
    {WH("Nora strode from Camp to Bridge.", "Where did Nora stride from Camp to?", "Bridge"), "to", false},
    {ABSENT("Nora strode from Camp to Bridge. Nora did not stride from Camp to Bridge.", "Where did Nora stride from Camp to?"), NULL, true},
    {WH("Nora slung the hammock from the beam.", "What did Nora sling the hammock from?", "the beam"), "from", false},
    {ABSENT("Nora slung the hammock from the beam. Nora did not sling the hammock from the beam.", "What did Nora sling the hammock from?"), NULL, true},
    {WH("Nora reclassified the sample as a mineral.", "What did Nora reclassify the sample as?", "a mineral"), "as", false},
    {ABSENT("Nora reclassified the sample as a mineral. Nora did not reclassify the sample as a mineral.", "What did Nora reclassify the sample as?"), NULL, true},
    {WH("Nora instructed Lio in weaving.", "What did Nora instruct Lio in?", "weaving"), "in", false},
    {ABSENT("Nora instructed Lio in weaving. Nora did not instruct Lio in weaving.", "What did Nora instruct Lio in?"), NULL, true},
    {WH("Nora convicted Lio of fraud.", "What did Nora convict Lio of?", "fraud"), "of", false},
    {ABSENT("Nora convicted Lio of fraud. Nora did not convict Lio of fraud.", "What did Nora convict Lio of?"), NULL, true},
    {WH("Nora plodded from Alder to Brook.", "Where did Nora plod from Alder to?", "Brook"), "to", false},
    {ABSENT("Nora plodded from Alder to Brook. Nora did not plod from Alder to Brook.", "Where did Nora plod from Alder to?"), NULL, true},
};

static bool same_answer(const ChatCase *c, const char *answer)
{
    const Case *t = &c->source;
    if (!answer || !t->answer) return false;
    if (t->polar) return chat_equal(answer, !strcmp(t->answer, "一致") ? "Yes" : "No");
    if (hm_same(answer, t->answer)) return true;
    if (!c->role_marker) return false;
    const size_t n = strlen(c->role_marker);
    return strlen(answer) > n && !strncmp(answer, c->role_marker, n) &&
           answer[n] == ' ' && hm_same(answer + n + 1, t->answer);
}

static bool same_proof(const char *actual, const char *expected)
{
    if (!actual || !expected) return false;
    const size_t n = strlen(actual), m = strlen(expected);
    return (n == m || (n + 1 == m && expected[m - 1] == '.')) &&
           !memcmp(actual, expected, n);
}

static size_t run_chat(void)
{
    const MdChatConfig cfg = {.knowledge_path = "data/knowledge.tsv",
                              .vocabulary_path = "data/vocabulary.tsv"};
    MdChat *chat = md_chat_open(&cfg);
    if (!chat) return 0;
    size_t pass = 0;
    for (size_t i = 0; i < sizeof chats / sizeof *chats; ++i) {
        const ChatCase *c = chats + i;
        const Case *t = &c->source;
        ChatBuf input = {0};
        MdChatReply reply = {0};
        bool ok = cb_fmt(&input, "Passage: %s\nQuestion: %s", t->body, t->question) &&
                  md_chat_turn(chat, input.s, &reply);
        const ResultSet *accepted = &chat->reading_index.accepted;
        ok = ok && reply.decision_actions && !reply.web_searches;
        if (t->answer) {
            ok = ok && reply.resolved && same_answer(c, reply.text) &&
                 accepted->n == 1 && accepted->complete && accepted->items[0].supplied &&
                 accepted->items[0].kind == RESULT_SOURCE_ANSWER &&
                 chat_equal(accepted->items[0].value, reply.text) &&
                 same_proof(accepted->items[0].document, t->proof);
        } else {
            ok = ok && !reply.resolved && !accepted->n;
            if (c->conflict) ok = ok && reply.text && strstr(reply.text, "conflicting evidence");
        }
        if (!ok) fprintf(stderr, "chat %zu: %s -> %s (resolved=%d, proof=%s)\n", i,
                         t->question, reply.text ? reply.text : "(none)", reply.resolved,
                         accepted->n && accepted->items[0].document ?
                         accepted->items[0].document : "(none)");
        pass += ok;
        md_chat_reply_free(&reply);
        free(input.s);
    }
    md_chat_close(chat);
    printf("ordinary entry: %zu/%zu\n", pass, sizeof chats / sizeof *chats);
    return pass;
}

#define COUNT(A) (sizeof(A) / sizeof *(A))
int main(void)
{
    Knowledge k = {0};
    if (!kb_open(&k, "data/knowledge.tsv", "data/vocabulary.tsv", NULL)) return 2;
    size_t pass = 0;
    pass += run_cases(&k, attachment, COUNT(attachment), "attachment");
    pass += run_cases(&k, evaluation, COUNT(evaluation), "evaluation");
    pass += run_cases(&k, compliance, COUNT(compliance), "compliance");
    pass += run_cases(&k, journey, COUNT(journey), "journey");
    pass += run_followups(&k);
    pass += run_corrections(&k);
    pass += run_chat();
    const size_t n = COUNT(attachment) + COUNT(evaluation) + COUNT(compliance) + COUNT(journey) + COUNT(followups) + COUNT(corrections) + COUNT(chats);
    printf("new independent valency cases: %zu/%zu\n", pass, n);
    kb_close(&k);
    return pass == n ? 0 : 1;
}
