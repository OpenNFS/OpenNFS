#pragma once

namespace OpenNFS::NFS4 {
    // Original road-row progress, independent of physics, controllers and race
    // presentation. A race rules implementation can consume or replace this.
    struct RaceProgress {
        int previousRow{};
        int completedLaps{};
        int reverseCrossings{};
        int totalRowsTravelled{};
    };

    // 0x0044def0. Crossing backwards creates a debt: crossing forwards again
    // pays it off before another lap can count. The original uses the outer
    // thirds of the road to distinguish wraparound from ordinary row changes.
    inline void UpdateLapCrossing(RaceProgress &progress, int row, int rowCount, bool reversed) {
        int const previous = progress.previousRow;
        if (row == previous) return;
        progress.previousRow = row;
        int const third = rowCount / 3;
        int direction;
        if (row < third && previous > third * 2) direction = 1;
        else if (row > third * 2 && previous < third) direction = -1;
        else return;
        if (reversed) direction = -direction;
        if (direction < 1) ++progress.reverseCrossings;
        else if (progress.reverseCrossings == 0) ++progress.completedLaps;
        else --progress.reverseCrossings;
    }

    // 0x0044e0d0. This is the game's ordering coordinate, not physical distance.
    // In reverse races row zero contributes rowCount, rather than zero.
    inline void UpdateRaceProgress(RaceProgress &progress, int row, int rowCount, bool reversed) {
        progress.totalRowsTravelled = progress.reverseCrossings < 1 ?
            progress.completedLaps * rowCount + (reversed ? rowCount - row : row) : 0;
    }
}
