#pragma once

// clang-format off
#include "CoreMinimal.h"
#include "../PacGridTypes.h"
// clang-format on

// Bits of a wall neighbour mask, clockwise from North. North = +Y, East = +X.
namespace PacWallBits
{
constexpr uint8 N  = 1 << 0;
constexpr uint8 NE = 1 << 1;
constexpr uint8 E  = 1 << 2;
constexpr uint8 SE = 1 << 3;
constexpr uint8 S  = 1 << 4;
constexpr uint8 SW = 1 << 5;
constexpr uint8 W  = 1 << 6;
constexpr uint8 NW = 1 << 7;
}  // namespace PacWallBits

// Which wall piece a tile needs and how far to turn it. QuarterTurns is the
// number of CLOCKWISE quarter turns (seen from above, North up) from the piece's
// base orientation. In Unreal that is a yaw of -90 * QuarterTurns degrees.
struct FPacWallPlacement
{
    EPacWallPiece Piece        = EPacWallPiece::Alone;
    int32         QuarterTurns = 0;
};


/**
 * The maze as plain data: tiles plus the questions you can ask about them.
 *
 * This is NOT a UObject, Actor or USTRUCT. It needs no World, so it can be
 * built from a string and unit tested on its own (see Tests/PacGridSpec.cpp).
 * APacMaze owns one and only adds the Unreal side (world positions, camera,
 * debug drawing).
 *
 * Coordinates: X grows to the right, Y grows with the row index in the layout
 * text (row 0 of the text is Y = 0). EPacDirection::Up means Y + 1.
 */
struct PACMANGAME_API FPacGrid
{
public:

    // -------------------- building --------------------

    // Parses a text layout. '#' wall, '.' pellet, 'o' power pellet, '-' empty,
    // 'H' ghost house (inside floor, no pellets), 'T' tunnel (no pellets),
    // 'D' ghost house door.
    // Line endings may be \n or \r\n, trailing blank lines are ignored.
    // On failure returns false, leaves OutGrid empty and fills OutError.
    static bool TryParse(FString const & Layout,
                         FIntPoint       ExpectedSize,
                         FPacGrid &      OutGrid,
                         FString &       OutError);

    // -------------------- queries --------------------

    FIntPoint GetSize() const
    {
        return Size;
    }

    bool         IsValidPosition(FPacGridPosition const & Position) const;
    EPacTileType GetTile(FPacGridPosition const & Position) const;
    bool TryGetTile(FPacGridPosition const & Position, EPacTileType & OutTile) const;
    // Walkable = not a wall, and:
    //   maze with a door: the door only while it is open (the house behind it
    //                     is plain floor, the door is the only barrier);
    //   maze without one: not the ghost house.
    // Pass true to ignore both the door and the house rule.
    bool IsWalkable(FPacGridPosition const & Position,
                    bool                     bAllowGhostHouse = false) const;
    bool IsGhostHouse(FPacGridPosition const & Position) const;
    bool IsTunnel(FPacGridPosition const & Position) const;
    bool IsGhostDoor(FPacGridPosition const & Position) const;
    bool HasGhostDoor() const
    {
        return bHasGhostDoor;
    }
    void SetGhostDoorOpen(bool const bOpen)
    {
        bGhostDoorOpen = bOpen;
    }
    bool TryGetNeighbor(FPacGridPosition const & Position,
                        EPacDirection            Direction,
                        FPacGridPosition &       OutNeighbor) const;

    // Like TryGetNeighbor, but an open tile on the edge of the grid connects to
    // the open tile on the opposite edge: this is the tunnel. Leaving the grid
    // through a wall, or arriving at a wall, is still blocked. Use this for
    // anything that moves or searches; TryGetNeighbor never wraps.
    bool TryGetNeighborWrapping(FPacGridPosition const & Position,
                                EPacDirection            Direction,
                                FPacGridPosition &       OutNeighbor) const;

    // True if From -> To is a tunnel step (the two tiles are not adjacent).
    static bool IsWrapStep(FPacGridPosition const & From,
                           FPacGridPosition const & To);


    // how many tile of the specified tiles exist in the map
    int32 CountTiles(EPacTileType TileType) const;

    // -------------------- wall pieces (auto-tiling) --------------------

    // The 8 neighbours of Position as a bit mask (see PacWallBits): a bit is set
    // when that neighbour is a wall. Tiles outside the grid count as walls when
    // bOutsideIsWall is true, so the border walls join up with the outside.
    uint8 GetWallMask(FPacGridPosition const & Position,
                      bool                     bOutsideIsWall = true) const;

    // Clears the diagonal bits that cannot change the look of the tile: a
    // diagonal only counts if the two cardinal neighbours next to it are set.
    // 256 raw masks become 47 reduced ones.
    static uint8 ReduceWallMask(uint8 RawMask);

    // Turns a mask clockwise by Turns quarter turns (any integer).
    static uint8 RotateWallMask(uint8 Mask, int32 Turns);

    // The mask of a piece in its base orientation.
    static uint8 GetBaseWallMask(EPacWallPiece Piece);

    // Piece + rotation for a REDUCED mask. Rotating GetBaseWallMask(Piece) by
    // QuarterTurns gives back exactly ReducedMask. For symmetric pieces the
    // smallest valid number of turns is returned.
    static FPacWallPlacement ClassifyWallMask(uint8 ReducedMask);

    // A plainer piece to use when a piece has no mesh: the "filled" versions
    // fall back to the open one with the same walls around (CornerFilled ->
    // Corner, TeeFilled -> TeeOpen, CrossFill3 -> CrossOpen ...). Because the
    // four side neighbours are the same, the same QuarterTurns still fit.
    // Returns false for the pieces that have nothing plainer.
    static bool TryGetWallPieceFallback(EPacWallPiece   Piece,
                                        EPacWallPiece & OutFallback);
    // Where the door piece goes: turned so that its South side faces the
    // neighbouring house tile. False if Position is not a door tile.
    bool TryGetDoorPlacement(FPacGridPosition const & Position,
                             FPacWallPlacement &      OutPlacement) const;


    // False if Position is not a wall.
    bool TryGetWallPlacement(FPacGridPosition const & Position,
                             bool                     bOutsideIsWall,
                             FPacWallPlacement &      OutPlacement) const;


    // -------------------- changing --------------------

    void SetTile(FPacGridPosition const & Position, EPacTileType TileType);

    // -------------------- path finding --------------------

    // Breadth-first search from Start to Target over walkable tiles.
    // Returns the FIRST STEP of a shortest path in OutFirstStep.
    //
    // ForbiddenFirstStep: this direction may not be used for the first step
    // (pass the opposite of the travel direction to forbid reversing, or
    // EPacDirection::None to allow everything). Later steps are unrestricted.
    //
    // Ties are broken in the order Up, Down, Left, Right.
    // Returns false if Start or Target is not walkable, Start == Target, or
    // no route exists. OutFirstStep is None in that case.
    bool FindFirstStep(FPacGridPosition const & Start,
                       FPacGridPosition const & Target,
                       EPacDirection            ForbiddenFirstStep,
                       EPacDirection &          OutFirstStep,
                       bool                     bAllowGhostHouse = false) const;
    // Number of steps from Origin to every tile, over walkable tiles (a tunnel
    // step counts as one step). OutDistances has one entry per tile; read it
    // with GetFieldDistance(). Unreachable tiles hold INDEX_NONE (-1).
    // Returns false (and fills everything with INDEX_NONE) if Origin is not
    // walkable.
    bool BuildDistanceField(FPacGridPosition const & Origin,
                            TArray<int32> &          OutDistances,
                            bool bAllowGhostHouse = false) const;

    // One entry of a field made by BuildDistanceField. INDEX_NONE if the
    // position is outside the grid or unreachable.
    int32 GetFieldDistance(TArray<int32> const &    Field,
                           FPacGridPosition const & Position) const;

    // Where should something at Fleer run to, to get away from Threat?
    // Picks the tile that is farthest from the Threat among the tiles Fleer
    // reaches strictly before the Threat does (so it never runs into a trap
    // the Threat can close first). Fleer's own tile is not a target.
    // False if there is no such tile (cornered): the caller picks something
    // else. Ties go to the first tile in row order (Y, then X).
    bool FindFleeTarget(FPacGridPosition const & Fleer,
                        FPacGridPosition const & Threat,
                        FPacGridPosition &       OutTarget,
                        bool bAllowGhostHouse = false) const;


    // Finds the walkable tile closest to Desired (Manhattan distance). Desired
    // may be inside a wall or outside the grid. Returns the walkable tile
    // itself if Desired is already walkable. False only if nothing is walkable.
    bool FindNearestWalkable(FPacGridPosition const & Desired,
                             FPacGridPosition &       OutPosition,
                             bool bAllowGhostHouse = false) const;

private:

    int32 GetIndex(FPacGridPosition const & Position) const;

    FIntPoint            Size = FIntPoint::ZeroValue;
    TArray<EPacTileType> Tiles;
    bool                 bHasGhostDoor  = false;
    bool                 bGhostDoorOpen = false;
};
