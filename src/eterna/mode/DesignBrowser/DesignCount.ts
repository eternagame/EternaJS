import StringUtil from 'flashbang/util/StringUtil';

/** How much is known about the design counts shown in the design browser */
export enum DesignCountState {
    /** Solutions are being loaded for the first time, so no counts are available yet */
    LOADING = 'loading',
    /** Solution counts are available */
    LOADED = 'loaded',
    /** Loading failed and no counts are available */
    UNAVAILABLE = 'unavailable'
}

/**
 * Build the status line that shows how many designs match the current filters,
 * relative to the total number of designs for the puzzle.
 */
export function formatDesignCountText(
    state: DesignCountState,
    filteredCount: number,
    totalCount: number | null
): string {
    switch (state) {
        case DesignCountState.LOADING:
            return 'Loading designs...';
        case DesignCountState.LOADED: {
            const filtered = StringUtil.formatNumber(filteredCount);
            if (totalCount == null) {
                return `Showing ${filtered} ${filteredCount === 1 ? 'design' : 'designs'}`;
            }
            return `Showing ${filtered} of ${StringUtil.formatNumber(totalCount)} designs`;
        }
        case DesignCountState.UNAVAILABLE:
        default:
            return '';
    }
}
