import {DesignCountState, formatDesignCountText} from '../DesignCount';

describe('formatDesignCountText', () => {
    test('shows filtered and total counts with thousands separators', () => {
        expect(formatDesignCountText(DesignCountState.LOADED, 1200, 250000))
            .toBe('Showing 1,200 of 250,000 designs');
    });

    test('shows all results when no designs are filtered out', () => {
        expect(formatDesignCountText(DesignCountState.LOADED, 250000, 250000))
            .toBe('Showing 250,000 of 250,000 designs');
    });

    test('shows zero matches when every design is filtered out', () => {
        expect(formatDesignCountText(DesignCountState.LOADED, 0, 250000))
            .toBe('Showing 0 of 250,000 designs');
    });

    test('handles a puzzle with no designs', () => {
        expect(formatDesignCountText(DesignCountState.LOADED, 0, 0))
            .toBe('Showing 0 of 0 designs');
    });

    test('omits the total when it is unknown', () => {
        expect(formatDesignCountText(DesignCountState.LOADED, 1200, null))
            .toBe('Showing 1,200 designs');
        expect(formatDesignCountText(DesignCountState.LOADED, 1, null))
            .toBe('Showing 1 design');
    });

    test('shows a loading message while the initial load is in progress', () => {
        expect(formatDesignCountText(DesignCountState.LOADING, 0, null))
            .toBe('Loading designs...');
    });

    test('shows no count when loading failed', () => {
        expect(formatDesignCountText(DesignCountState.UNAVAILABLE, 0, null))
            .toBe('');
    });

    test('formats small and large counts', () => {
        expect(formatDesignCountText(DesignCountState.LOADED, 1, 999))
            .toBe('Showing 1 of 999 designs');
        expect(formatDesignCountText(DesignCountState.LOADED, 1000, 1000000))
            .toBe('Showing 1,000 of 1,000,000 designs');
    });
});
