import type { Metadata } from 'next';

import './globals.css';

export const metadata: Metadata = {
  title: 'Parcel Box',
  description:
    'Live state of the smart parcel box: deliveries, lock, door, temperature, and remote unlock.',
};

export default function RootLayout({ children }: { children: React.ReactNode }) {
  return (
    <html lang="en">
      <body>{children}</body>
    </html>
  );
}
